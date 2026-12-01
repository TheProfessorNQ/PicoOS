# Network Scanner

Open Network Scanner and choose W5500 Ethernet or Wi-Fi. Discovery starts when you press Enter. F3 reopens the interface picker. Wi-Fi joins a saved network on demand. Switching interfaces starts a fresh list. Replies appear in numeric IPv4 order. New replies preserve a manually selected device. Devices awaiting an address follow in MAC order. The status line shows the address being checked and the end of the subnet.

ARP supplies the address and MAC. The scanner also listens on UDP port 67 for direct BOOTP and DHCP client requests, including after the address sweep finishes. An unconfigured controller appears by MAC as **No IPv4**. Only a confirmed address replaces that status. DHCP option 12 supplies an advertised hostname when the client sends one during observation. On PicoOS with DNS-SD support, the same listener asks nearby devices for their advertised services. Printers, workstations, SMB file servers, media receivers, Apple mobile devices and HomeKit accessories can identify themselves while already online. The main list shows the role and advertised name as replies arrive. A profile lists the service evidence and its actual port. Devices that provide only an address and MAC can remain unknown.

| Where | Action | Result |
| --- | --- | --- |
| Devices | Enter on a row | Open its profile with a type icon, evidence, address and MAC. The automatic check covers eight TCP ports: 22, 80, 443, 445, 502, 631, 9100 and 64000. |
| Device profile | F4 | Save a local label for the observed MAC. Enter saves, Escape cancels, and saving an empty label removes it. Labels survive refresh and relaunch. |
| Devices | F2, enter a port, then Scan | List devices accepting TCP connections on that port across the selected interface's IPv4 subnet. For a Keyence installation, try 64000. |
| Device services | F2, enter the first and last ports, then Scan | Check that inclusive range on the selected device. Use the same number in both fields for a single port. |
| During a scan | Escape | Stop the scan and keep the results obtained so far. |
| Results | Escape | Return to the preceding list. |
| Either list | F1 | Refresh the device inventory. |

The TCP checks open one connection at a time, send no application data, and close it. Port labels such as SSH are conventional uses. A missing result can mean the device was quiet, a connection was refused, or the deadline expired. UDP has no connection handshake. The scanner recognizes BOOTP/DHCP requests and DNS-SD replies. The scanner never assigns an address. A device with no IPv4 address must emit a recognizable frame on the same broadcast domain to be discoverable.

The app holds up to 64 devices, 24 DNS-SD instances, 32 advertised host addresses and 64 open TCP ports in a device's current results. It flags partial results when storage fills. Refresh or exit clears the inventory. Wi-Fi can only show clients and broadcasts visible to the station. Access point isolation or a separate VLAN can hide a wired device from a wireless scan.

The profile distinguishes the configured gateway, hostname clues (likely phone, computer, smart light, printer or NAS), possible print/file services, BOOTP/DHCP clients and unknown devices. A local label names the row independently of the evidence used to estimate its type. The app stores up to 64 labels of 24 printable ASCII characters in its private SD data.
