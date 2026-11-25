# Isolated static-IP / BOOTP audit — 2026-11-20

## Trigger and scope

User reports BOOTP never reaches listening: SET ETHERNET ADDRESS / CHECK CABLE.
Manual Calc address192.168.1.237, mask255.255.255.0; gateway/DNS optional zeros
are the suspected cause. After reseating cables, Settings alternates NO LINK
and FIX; physical Ethernet link light drops too. User clarifies this occurs
through a switch, not just a direct Calc-to-Keyence connection. Their normal
network has a steady link. Do not treat crossover cabling as an established
diagnosis. The user subsequently confirmed the steady normal-network comparison
used the same static address and zero gateway/DNS. Their NF-8209 Pro CONT and QC
tests passed, and Flash worked against the Calc and the TRENDnet switch. The
Calc still alternates NO LINK/FIX when connected at the Keyence setup. These
results reduce the likelihood of a simple cable fault; they do not establish
whether firmware, PHY negotiation or an electrical condition causes the drop.

No live Calc, network, PC adapter/firewall, or firmware changes during this audit.
Only host test coverage and documentation changed.
The subsequent observer implementation is recorded separately in
[Ethernet link observer](ETHERNET_LINK_OBSERVER_2026-11-20.md).

## Paths inspected

- sdk/src/ip_settings.cpp and ip_settings_ui.cpp: zero gateway/DNS accepted;
  empty text is rejected by the dotted-quad parser. An optional nonzero gateway
  must be a distinct usable host on the configured subnet.
- firmware/src/app/wired_settings.cpp: save formats zeros explicitly into
  wired.cfg, load validates/retains them; no router probe or DNS query.
- sdk/src/w5500.cpp: parser/make_network_configuration retain zero gateway.
  GAR writes four bytes at0x0001, subnet at0x0005, MAC at0x0009, IP at0x000f.
  DNS is not a W5500 hardware register or a BOOTP listening prerequisite.
- EthernetSettings save applies one explicit hardware reset/reinitialization.
  Static backend polling exits immediately; it does not run the DHCP client.
  Normal status reads read PHYCFGR at0x002e; no periodic PHY/reset write exists
  in this path. App UDP opens socket6/port67 without resetting the module.
- BOOTP query checks linked/configured before listening, so the combined error
  message does not distinguish absence of carrier from absence of an IP.
  Ethernet Settings also maps a failed link-register read to NO LINK. Neither
  message alone proves actual PHY state; the user's physical light drop remains
  an important additional observation. This diagnostic ambiguity is not fixed
  by this audit and is not an explanation of the actual light dropping.

Register addresses/PHY reset behavior cross-checked against WIZnet's
[W5500 datasheet](https://docs.wiznet.io/img/products/w5500/W5500_ds_v110e.pdf),
common-register map and PHYCFGR description. Zero gateway is not written to
the PHY configuration register.

## Added executable coverage

Extended calc_wifi_profile_tests to toggle the actual shared IP editor from
DHCP to static and save exactly192.168.1.237/24, gateway0/DNS0; accepted values
match the intended configuration.

Extended calc_w5500_dhcp_backend_tests with the real resident W5500 backend,
real PIO SPI HAL and real BOOTP parser/reply builder, using simulated chip wires:

1. Start from a live DHCP lease, parse the exact static config file, initialize
   static mode and verify published address and actual writes to chip registers.
2. Confirm old DHCP socket/lease stops and BOOTP interface reports configured/up.
3. Open UDP67, advance the simulated clock ten minutes with600 polls/queries,
   and confirm configuration survives prior DHCP deadlines.
4. Deliver a BOOTP request through the UDP receive ring into the app parser;
   build/send a zero-gateway/DNS assignment as a broadcast response.
5. Exit/reclaim app resources, then simulate link loss/recovery; static address
   remains configured and link recovery does not require a router or reset.
6. Count writes at the wire header and hardware reset pin: after initialization,
   these operations perform no common-register writes or hardware resets; the
   common register image including PHY remains unchanged.

Three focused suites pass: calc_wifi_profile_tests,
calc_w5500_dhcp_backend_tests, calc_aligned_w5500_backend_tests. Build output:
build/static-ip-audit-build.log; test output: build/static-ip-audit-tests.log.
The elapsed test runtime is under one second; simulated ten-minute time is
not a physical soak or ten minutes of real network traffic.

## Conclusion and next step

No zero-gateway/DNS or leftover-DHCP reset defect reproduced in this audited
path. This does not clear the physical failure or establish its cause. Keep the
issue open. Compare the stable and failing networks with identical static
settings, then capture actual PHY/reset/configuration state on the failing
setup when practical. Do not force a PHY mode, blame wiring, restore the removed
Windows DHCP server, or flash speculative changes based on the host pass.
