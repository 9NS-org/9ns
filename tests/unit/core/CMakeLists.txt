# Core services, configuration, and the control socket.
nine_add_test(nine_harness_tests test_harness.cpp LINK nine_core)
nine_add_test(nine_byte_lru_tests test_byte_lru.cpp LINK nine_core STRICT_WARNINGS)
nine_add_test(nine_dnssvc_tests test_dnssvc.cpp LINK nine_core STRICT_WARNINGS)
nine_add_test(nine_dnsserve_tests test_dnsserve.cpp LINK nine_core STRICT_WARNINGS)
nine_add_test(nine_ctlsvc_tests test_ctlsvc.cpp LINK nine_core STRICT_WARNINGS)
