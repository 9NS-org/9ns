// Command dnssecdenial regenerates cpp/tests/testdata/dnssec_denial.txt.
package main

import (
	"crypto"
	"encoding/hex"
	"fmt"
	"sort"
	"strings"
	"time"

	"github.com/miekg/dns"
)

const (
	zone    = "example.com."
	ttl     = uint32(3600)
	hashAlg = dns.SHA1
	iters   = uint16(10)
	salt    = "ab12"
)

type signer struct {
	key  *dns.DNSKEY
	priv crypto.Signer
}

func newSigner() *signer {
	key := &dns.DNSKEY{
		Hdr:       dns.RR_Header{Name: zone, Rrtype: dns.TypeDNSKEY, Class: dns.ClassINET, Ttl: ttl},
		Flags:     257,
		Protocol:  3,
		Algorithm: dns.RSASHA256,
	}
	priv, err := key.Generate(2048)
	if err != nil {
		panic(err)
	}
	return &signer{key: key, priv: priv.(crypto.Signer)}
}

func (s *signer) sign(rrset []dns.RR) *dns.RRSIG {
	hdr := rrset[0].Header()
	sig := &dns.RRSIG{
		Hdr:         dns.RR_Header{Name: hdr.Name, Rrtype: dns.TypeRRSIG, Class: dns.ClassINET, Ttl: hdr.Ttl},
		TypeCovered: hdr.Rrtype,
		Algorithm:   s.key.Algorithm,
		Labels:      uint8(dns.CountLabel(hdr.Name)),
		OrigTtl:     hdr.Ttl,
		Expiration:  uint32(time.Now().Add(48 * time.Hour).Unix()),
		Inception:   uint32(time.Now().Add(-1 * time.Hour).Unix()),
		KeyTag:      s.key.KeyTag(),
		SignerName:  s.key.Hdr.Name,
	}
	if err := sig.Sign(s.priv, rrset); err != nil {
		panic(err)
	}
	return sig
}

func hdr(name string, t uint16) dns.RR_Header {
	return dns.RR_Header{Name: name, Rrtype: t, Class: dns.ClassINET, Ttl: ttl}
}
func zoneRecords() map[string][][]dns.RR {
	sets := map[string][][]dns.RR{}
	add := func(rr dns.RR) {
		n := rr.Header().Name
		sets[n] = append(sets[n], []dns.RR{rr})
	}
	add(&dns.SOA{Hdr: hdr(zone, dns.TypeSOA), Ns: "ns." + zone, Mbox: "hostmaster." + zone,
		Serial: 1, Refresh: 7200, Retry: 3600, Expire: 1209600, Minttl: 3600})
	add(&dns.NS{Hdr: hdr(zone, dns.TypeNS), Ns: "ns." + zone})
	add(&dns.A{Hdr: hdr(zone, dns.TypeA), A: []byte{192, 0, 2, 1}})
	add(&dns.A{Hdr: hdr("ns."+zone, dns.TypeA), A: []byte{192, 0, 2, 2}})
	add(&dns.NS{Hdr: hdr("sub."+zone, dns.TypeNS), Ns: "ns.sub." + zone})
	add(&dns.A{Hdr: hdr("www."+zone, dns.TypeA), A: []byte{192, 0, 2, 3}})
	return sets
}

// canonicalLess implements RFC 4034 §6.1 name ordering.
func canonicalLess(a, b string) bool {
	la := dns.SplitDomainName(strings.ToLower(a))
	lb := dns.SplitDomainName(strings.ToLower(b))
	for i := 1; i <= len(la) && i <= len(lb); i++ {
		x, y := la[len(la)-i], lb[len(lb)-i]
		if x != y {
			return x < y
		}
	}
	return len(la) < len(lb)
}

func sortedNames(sets map[string][][]dns.RR) []string {
	var names []string
	for n := range sets {
		names = append(names, n)
	}
	sort.Slice(names, func(i, j int) bool { return canonicalLess(names[i], names[j]) })
	return names
}

func typesAt(sets map[string][][]dns.RR, name string) []uint16 {
	var types []uint16
	for _, set := range sets[name] {
		types = append(types, set[0].Header().Rrtype)
	}
	return types
}

func nsecChain(sets map[string][][]dns.RR) map[string]dns.RR {
	names := sortedNames(sets)
	out := map[string]dns.RR{}
	for i, n := range names {
		next := names[(i+1)%len(names)]
		types := append(typesAt(sets, n), dns.TypeRRSIG, dns.TypeNSEC)
		out[n] = &dns.NSEC{Hdr: hdr(n, dns.TypeNSEC), NextDomain: next, TypeBitMap: types}
	}
	return out
}

func nsec3Owner(name string) string {
	return strings.ToLower(dns.HashName(name, hashAlg, iters, salt)) + "." + zone
}


func nsec3Chain(sets map[string][][]dns.RR, optOut bool) map[string]dns.RR {
	type entry struct {
		owner string
		types []uint16
	}
	var entries []entry
	for _, n := range sortedNames(sets) {
		if optOut && n == "sub."+zone {
			continue 
		}
		entries = append(entries, entry{owner: nsec3Owner(n), types: typesAt(sets, n)})
	}
	sort.Slice(entries, func(i, j int) bool { return entries[i].owner < entries[j].owner })
	subHash := nsec3Owner("sub." + zone)
	saltBytes, _ := hex.DecodeString(salt)
	out := map[string]dns.RR{}
	for i, e := range entries {
		next := entries[(i+1)%len(entries)].owner
		flags := uint8(0)
		if optOut {
			if e.owner < next {
				if e.owner < subHash && subHash < next {
					flags = 1
				}
			} else if subHash > e.owner || subHash < next {
				flags = 1
			}
		}
		out[strings.TrimSuffix(e.owner, "."+zone)] = &dns.NSEC3{
			Hdr:        hdr(e.owner, dns.TypeNSEC3),
			Hash:       hashAlg,
			Flags:      flags,
			Iterations: iters,
			SaltLength: uint8(len(saltBytes)),
			Salt:       salt,
			HashLength: 20,
			NextDomain: strings.Split(next, ".")[0],
			TypeBitMap: append(e.types, dns.TypeRRSIG, dns.TypeNSEC3),
		}
	}
	// Re-key by original owner name for convenience.
	byName := map[string]dns.RR{}
	for _, n := range sortedNames(sets) {
		if r, ok := out[strings.TrimSuffix(nsec3Owner(n), "."+zone)]; ok {
			byName[n] = r
		}
	}
	return byName
}

// coveringNSEC3 returns the NSEC3 record whose hash interval covers name.
func coveringNSEC3(chain map[string]dns.RR, name string) dns.RR {
	h := strings.ToLower(dns.HashName(name, hashAlg, iters, salt))
	for _, r := range chain {
		owner := strings.Split(r.Header().Name, ".")[0]
		next := r.(*dns.NSEC3).NextDomain
		if owner < h && h < next {
			return r
		}
		if next < owner && (h > owner || h < next) {
			return r
		}
	}
	panic("no covering NSEC3 for " + name)
}

func main() {
	s := newSigner()
	sets := zoneRecords()
	nsecs := nsecChain(sets)
	n3s := nsec3Chain(sets, false)
	n3opt := nsec3Chain(sets, true)

	var out strings.Builder
	write := func(expect string, m *dns.Msg) {
		m.SetEdns0(1232, false)
		wire, err := m.Pack()
		if err != nil {
			panic(err)
		}
		out.WriteString(expect + " " + hex.EncodeToString(wire) + "\n")
	}
	section := func(t string) { out.WriteString("== " + t + " ==\n") }

	appendSet := func(sec *[]dns.RR, rrs ...dns.RR) {
		*sec = append(*sec, rrs...)
		*sec = append(*sec, s.sign(rrs))
	}
	// appendTampered signs orig but emits bad instead, so the signature no
	// longer matches.
	appendTampered := func(sec *[]dns.RR, orig, bad dns.RR) {
		sig := s.sign([]dns.RR{orig})
		*sec = append(*sec, bad, sig)
	}
	dnskey := func() []dns.RR {
		k := *s.key
		return []dns.RR{&k}
	}
	query := func(name string, t uint16) *dns.Msg {
		q := new(dns.Msg)
		q.SetQuestion(name, t)
		return q
	}
	respond := func(q *dns.Msg, rcode int, ns []dns.RR) *dns.Msg {
		m := new(dns.Msg)
		m.SetRcode(q, rcode)
		m.Ns = ns
		m.Extra = append(dnskey(), s.sign(dnskey()))
		return m
	}
	soa := func() []dns.RR { return sets[zone][0] } 
	section("nsec")
	{
		var ns []dns.RR
		appendSet(&ns, soa()...)
		appendSet(&ns, nsecs[zone])
		write("secure", respond(query("nonexistent."+zone, dns.TypeA), dns.RcodeNameError, ns))
	}
	// NODATA www.example.com AAAA: the matching NSEC lists A but not AAAA.
	{
		var ns []dns.RR
		appendSet(&ns, soa()...)
		appendSet(&ns, nsecs["www."+zone])
		write("secure", respond(query("www."+zone, dns.TypeAAAA), dns.RcodeSuccess, ns))
	}
	// DS at the unsigned delegation sub.example.com: NSEC lists NS, no SOA.
	{
		var ns []dns.RR
		appendSet(&ns, nsecs["sub."+zone])
		write("insecure", respond(query("sub."+zone, dns.TypeDS), dns.RcodeSuccess, ns))
	}
	// NXDOMAIN below the unsigned delegation: the closest encloser is a
	// delegation point.
	{
		var ns []dns.RR
		appendSet(&ns, soa()...)
		appendSet(&ns, nsecs["sub."+zone])
		write("insecure", respond(query("foo.sub."+zone, dns.TypeA), dns.RcodeNameError, ns))
	}
	// NODATA at the apex for an unlisted type.
	{
		var ns []dns.RR
		appendSet(&ns, soa()...)
		appendSet(&ns, nsecs[zone])
		write("secure", respond(query(zone, dns.TypeMX), dns.RcodeSuccess, ns))
	}
	// NXDOMAIN with no NSEC at all: incomplete proof.
	{
		var ns []dns.RR
		appendSet(&ns, soa()...)
		write("bogus", respond(query("nonexistent."+zone, dns.TypeA), dns.RcodeNameError, ns))
	}
	// Tampered NSEC: the bitmap was changed after signing.
	{
		var ns []dns.RR
		appendSet(&ns, soa()...)
		bad := *nsecs[zone].(*dns.NSEC)
		bad.NextDomain = "tampered." + zone
		appendTampered(&ns, nsecs[zone], &bad)
		write("bogus", respond(query("nonexistent."+zone, dns.TypeA), dns.RcodeNameError, ns))
	}

	// ---- NSEC3 section ----
	section("nsec3")

	// NXDOMAIN nonexistent.example.com.
	{
		var ns []dns.RR
		appendSet(&ns, soa()...)
		ce := n3s[zone]
		cov := coveringNSEC3(n3s, "nonexistent."+zone)
		wild := coveringNSEC3(n3s, "*."+zone)
		appendSet(&ns, ce)
		appendSet(&ns, cov)
		if wild != ce && wild != cov {
			appendSet(&ns, wild)
		}
		write("secure", respond(query("nonexistent."+zone, dns.TypeA), dns.RcodeNameError, ns))
	}
	// NODATA www.example.com AAAA.
	{
		var ns []dns.RR
		appendSet(&ns, soa()...)
		appendSet(&ns, n3s["www."+zone])
		write("secure", respond(query("www."+zone, dns.TypeAAAA), dns.RcodeSuccess, ns))
	}
	// DS at the unsigned delegation.
	{
		var ns []dns.RR
		appendSet(&ns, n3s["sub."+zone])
		write("insecure", respond(query("sub."+zone, dns.TypeDS), dns.RcodeSuccess, ns))
	}
	// NXDOMAIN below the unsigned delegation.
	{
		var ns []dns.RR
		appendSet(&ns, soa()...)
		appendSet(&ns, n3s["sub."+zone])
		appendSet(&ns, coveringNSEC3(n3s, "foo.sub."+zone))
		write("insecure", respond(query("foo.sub."+zone, dns.TypeA), dns.RcodeNameError, ns))
	}
	// NXDOMAIN with only the closest-encloser record: the next-closer proof
	// is missing.
	{
		var ns []dns.RR
		appendSet(&ns, soa()...)
		appendSet(&ns, n3s[zone])
		write("bogus", respond(query("nonexistent."+zone, dns.TypeA), dns.RcodeNameError, ns))
	}
	// Unknown hash algorithm: an NSEC3 record with hash 2.
	{
		var ns []dns.RR
		appendSet(&ns, soa()...)
		bad := *n3s[zone].(*dns.NSEC3)
		bad.Hash = dns.SHA256
		appendSet(&ns, &bad)
		write("insecure", respond(query("nonexistent."+zone, dns.TypeA), dns.RcodeNameError, ns))
	}
	// Tampered NSEC3: iterations changed after signing.
	{
		var ns []dns.RR
		appendSet(&ns, soa()...)
		bad := *n3s[zone].(*dns.NSEC3)
		bad.Iterations++
		appendTampered(&ns, n3s[zone], &bad)
		write("bogus", respond(query("nonexistent."+zone, dns.TypeA), dns.RcodeNameError, ns))
	}

	// ---- NSEC3 opt-out section ----
	section("nsec3-optout")
	{
		cov := coveringNSEC3(n3opt, "sub."+zone).(*dns.NSEC3)
		if cov.Flags&1 == 0 {
			panic("opt-out covering record for sub has no opt-out flag")
		}
		var ns []dns.RR
		appendSet(&ns, soa()...)
		appendSet(&ns, n3opt[zone])
		appendSet(&ns, cov)
		write("insecure", respond(query("foo.sub."+zone, dns.TypeA), dns.RcodeNameError, ns))
	}
	{
		// RFC 5155 §8.5: the result is insecure exactly when the record
		// covering the next closer name carries the opt-out flag.
		cov := coveringNSEC3(n3opt, "nonexistent."+zone).(*dns.NSEC3)
		expect := "secure"
		if cov.Flags&1 != 0 {
			expect = "insecure"
		}
		var ns []dns.RR
		appendSet(&ns, soa()...)
		appendSet(&ns, n3opt[zone])
		appendSet(&ns, cov)
		if wild := coveringNSEC3(n3opt, "*."+zone); wild != n3opt[zone] && wild != dns.RR(cov) {
			appendSet(&ns, wild)
		}
		write(expect, respond(query("nonexistent."+zone, dns.TypeA), dns.RcodeNameError, ns))
	}

	fmt.Print(out.String())
}
