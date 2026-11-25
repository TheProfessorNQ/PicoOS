# BOOTP Assign

Native commissioning tool for a W5500 Ethernet connection. Start listening,
select a requesting MAC, enter IP/mask/gateway/DNS, then Assign. No TCP terminal
is embedded; use the separate TCP Terminal afterward. No permanent MAC database.
The assigned device must request BOOTP/DHCP. A session retains one selected
assignment for repeated requests/handshake, and stopping clears it.

Requires PicoOS ABI0.22 UDP service. Use a suitable Ethernet IP in OS Settings
before listening; `0.0.0.0` means no gateway/DNS. Assignment must be on that
subnet, must not be the Calc's address, and must be available on the network.
The app cannot detect every existing device or command vendor-specific permanent
storage. It shows a sent reply, not a false acknowledgement of target success.

Tab/Alt+Tab move focus; fields type immediately; Escape cancels/goes back;
F10 exits and closes the socket. Controls use partial redraws. The Windows
simulator currently shows unavailable UDP; host tests use isolated packet and
GUI fixtures, not the shop LAN. See `docs/BOOTP_AND_USB_KEYBOARD.md` for the
service contract and remaining hardware gates.
