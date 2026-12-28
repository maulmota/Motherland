# Play with a friend

Use the same desktop build. Either download matching copies from the [releases page](https://github.com/maulmota/Motherland/releases/latest) or build the same source revision with the [`internet` preset](../CONTRIBUTING.md#build-on-this-computer). The `desktop` preset supports LAN play only. Windows and Apple silicon players can join each other. Internet invites work without a game account, VPN, manual port forwarding or separate server.

## Host

1. Pick **Host Co-op**, choose your diver and set the difficulty. For two people and two companions, set **AI Crew** to **2**.
2. Choose **Host Setup → Start Host**. Wait for **Copy Invite** to light up in the lobby.
3. Choose **Copy Invite** and send the entire line in a private message. Keep Motherland open. Anyone holding the invite can try to join.
4. Once everyone is in, choose **Resume** and move or attack to begin. Guests can join during combat. **Esc** opens the menu if you want another copy of the invite.

![Host setup](../media/internet-host.png)

## Join

1. Copy the entire invite from the message.
2. Pick **Join Co-op**, choose your diver and select **Join Setup → Paste Invite**. You can also press **Ctrl+V** on Windows or **Command+V** on Mac in the join gallery.

![Guest setup](../media/internet-join.png)

## If a connection drops

Leave the game open while it tries to reconnect. If you land back on the join screen, choose **Retry Join** or paste the current invite. Your seat may be recoverable for up to 60 seconds. A host who returns to the main menu ends the session. Starting a new host creates a new invite.

If the host cannot create an invite, check that the game has internet access and choose **Retry Internet**. The public playtest depends on an external service for rendezvous. Network restrictions or service outages can still prevent a connection.

## How it works

Your computer runs the game simulation when you host. It decides movement, enemy behavior, damage, rewards and the current map. The internet transport uses encrypted [Iroh connections](https://docs.iroh.computer/about/faq). A relay helps the pair meet, and traffic switches to a direct path when available. If a direct connection fails, the relay can carry encrypted packets while the same host continues running the game.

The host and guests may learn each other's IP addresses. The relay can see connection metadata, including endpoint identifiers and traffic volume. Share invites only with people you trust. The [public relay pool](https://docs.iroh.computer/relays/rate-limiting) has rate limits and is intended for playtesting. The game creates a fresh endpoint for the session. It does not configure your router or publish a searchable lobby.

**Manual / LAN** is a separate mode for a trusted local network or [dedicated server](Private-server.md). It uses the existing unencrypted UDP protocol. A manual invite fills the address, port and key for you to check before selecting **Connect**.
