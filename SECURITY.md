# Security

Please do not open a public issue for a security problem. Use **Security → Report a vulnerability** on the GitHub page of this
project. Say what you found and how to repeat it.

Only the newest version gets fixes. The app has had no independent security review.

What to know:

- The engine is a Windows service with full rights, because the network driver needs them. The app has none. Everyone who is
  signed in at the computer can start and stop the engine and send it the few commands it knows. It takes no file names or
  programs to run. It cannot be reached from the network.
- The program folder can only be changed by administrators.
- An update only runs if its SHA-256 is the one in the release's `SHA256SUMS.txt`. The file is locked between the check and the start.
- The installer is not signed yet.
