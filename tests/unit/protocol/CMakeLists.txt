# DNS wire formats and DNSSEC.
nine_add_test(nine_dns_golden_tests test_dns_golden.cpp LINK nine_core SOURCE_DIR)
nine_add_test(nine_dnssec_tests test_dnssec.cpp LINK nine_core SOURCE_DIR)
