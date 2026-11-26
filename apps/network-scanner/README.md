# Network Scanner

Open Network Scanner. It starts on W5500 Ethernet. Press **F3 Interface** to choose Ethernet or Wi-Fi. Wi-Fi joins a saved network on demand. Switching interfaces starts a fresh device list. The list fills as local peers answer ARP requests. The app also listens on UDP port 67 for direct BOOTP and DHCP client requests. An unconfigured controller appears by MAC as **No IPv4**. Its requested address does not count as an assigned address. Powering up a BOOTP client while the scanner is open gives the Calc an opportunity to hear it.

| Where | Action | Result |
| --- | --- | --- |
| Devices | Enter on a row | Show the device address, MAC if observed, BOOTP evidence, and results of checking eight common TCP ports. |
| Devices | F2, enter a port, then Scan | List devices accepting TCP connections on that port across the selected interface's IPv4 subnet. For a Keyence installation, try 64000. |
| Device services | F2, enter the first and last ports, then Scan | Check that inclusive range on the selected device. Use the same number in both fields for a single port. |
| During a scan | Escape | Stop the scan and keep the results obtained so far. |
| Results | Escape | Return to the preceding list. |
| Either list | F1 | Refresh the device inventory. |

The TCP checks open one connection at a time, send no application data, and close it. Port labels such as SSH are conventional uses. A missing result can mean the device was quiet, a connection was refused, or the deadline expired. UDP has no connection handshake. This version reports the UDP protocol it actually recognizes, BOOTP/DHCP. The scanner never assigns an address. A device with no IPv4 address must emit a recognizable frame on the same broadcast domain to be discoverable.

The app holds up to 64 devices and 64 open TCP ports in a device's current results. It flags partial results when storage fills. Refresh or exit clears the inventory. Wi-Fi can only show clients and broadcasts visible to the station. Access point isolation or a separate VLAN can hide a wired device from a wireless scan.
