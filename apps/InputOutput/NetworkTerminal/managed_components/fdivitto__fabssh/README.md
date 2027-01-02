# FabSSH

**SSH client library for the ESP32, as a native ESP-IDF component**


FabSSH connects an ESP32 to an SSH server: interactive shells, remote commands and TCP tunnels. It is written from
scratch in C++ on top of the mbedTLS included in ESP-IDF: no third-party library is required.

FabSSH is only a client: it isn't an SSH server.


## Features

- **Channels**: shell with pseudo terminal (resizable), commands with exit status and separate standard error, subsystems, TCP
  connections through the server (like `ssh -W`). Several channels on the same connection
- **Authentication**: password, public key, keyboard-interactive (one time codes), and combinations of them
- **Private keys**: Ed25519, ECDSA nistp256, RSA from 2048 to 4096 bit, in OpenSSH and PEM format. Ed25519 keys can be generated
  on the board
- **Host key verification**: always done. Known hosts saved in flash (NVS), or in a storage of the application
- Usable by several tasks at the same time, no task created by the library
- Renewal of the keys, strict key exchange (countermeasure to the Terrapin attack), keep alive

| | Supported algorithms |
|---|---|
| Key exchange | `curve25519-sha256`, `ecdh-sha2-nistp256` |
| Host keys | `ssh-ed25519`, `ecdsa-sha2-nistp256`, `rsa-sha2-512`, `rsa-sha2-256` |
| Ciphers | `aes128-ctr`, `aes256-ctr`, `aes128-gcm@openssh.com`, `aes256-gcm@openssh.com` |
| MAC | `hmac-sha2-256`, `hmac-sha2-512`, also in the `-etm@openssh.com` variants |

Not supported: SFTP and SCP (`Channel::subsystem("sftp")` gives access to the raw protocol), forwarding of remote ports, X11 and
agent, compression, post-quantum key exchange, `chacha20-poly1305`, SHA-1 signatures (`ssh-rsa`), OpenSSH private keys protected by a passphrase
(remove it from a copy with `ssh-keygen -p`, or use an encrypted PKCS#8 PEM file).


## Requirements

ESP-IDF **v6.1** or newer (built with v6.1.1 for ESP32, ESP32-S3 and ESP32-C3).

The default configuration of mbedTLS has everything that is necessary. The task that connects and authenticates executes the public
key cryptography: give it at least 8 KB of stack (the examples use 12 KB). Measured on an ESP32: 3.6 KB used by the SSHShell example,
with an Ed25519 host key and password authentication. RSA and ECDSA keys have not been measured.


## Using FabSSH in your project

Copy `components/fabssh` into the `components` folder of the project, or specify its path in `main/idf_component.yml`:

```yaml
dependencies:
  fdivitto/fabssh:
    version: "^1.0.0"
    override_path: "/path/to/FabSSH/components/fabssh"
```

Then require it in `main/CMakeLists.txt`:

```cmake
idf_component_register(SRCS "main.cpp" REQUIRES fabssh)
```

### Execute a command

```cpp
#include "fabssh.h"

fabssh::NVSKnownHosts knownHosts;      // requires nvs_flash_init()

void uname()
{
  fabssh::Session session;
  session.setKnownHosts(&knownHosts);
  session.onHostKey([](fabssh::HostKey const & key, fabssh::HostKeyStatus status) {
    printf("%s %s\n", key.typeName(), key.fingerprint().c_str());
    return status == fabssh::HostKeyStatus::Unknown;      // trust on first use, refuse a changed key
  });

  if (!session.connect("192.168.1.10") || !session.authPassword("user", "password")) {
    printf("%s\n", session.errorMessage().c_str());
    return;
  }

  fabssh::Channel channel(session);
  if (channel.open() && channel.exec("uname -a")) {
    char buf[128];
    int len;
    while ((len = channel.read(buf, sizeof(buf), -1)) > 0)
      fwrite(buf, 1, len, stdout);
    printf("exit status %d\n", channel.exitStatus());
  }
}
```

### Interactive shell

```cpp
fabssh::Channel channel(session);
if (channel.open() && channel.requestPTY("xterm-256color", 80, 25) && channel.shell()) {
  while (channel.isOpen()) {
    char buf[256];
    int len = channel.read(buf, sizeof(buf), 10);     // waits at most 10 ms
    if (len > 0)
      terminalWrite(buf, len);
    if (keyPressed())
      channel.write(&key, 1);
  }
}
```

Reading and writing can also be done by two different tasks.

### Public key

```cpp
fabssh::PrivateKey key;
if (key.load(savedText) != fabssh::KeyError::None) {
  key.generate();                                        // Ed25519
  save(key.save());                                      // text, OpenSSH format
}
printf("%s\n", key.publicKey("esp32").c_str());          // line for ~/.ssh/authorized_keys
session.authPublicKey("user", key);
```

The complete reference is in the comments of [fabssh.h](https://github.com/fdivitto/FabSSH/tree/main/components/fabssh/src/fabssh.h) and
[sshkeys.h](https://github.com/fdivitto/FabSSH/tree/main/components/fabssh/src/sshkeys.h).


## Security

- `connect()` fails when nobody decides about an unknown host key: set `onHostKey()`, and show the fingerprint to the user. A
  *changed* key may be an attack: don't accept it automatically.
- Private keys and known hosts in NVS are readable by anyone who can read the flash. When this matters enable the flash encryption
  or the NVS encryption of ESP-IDF.
- The random numbers of the ESP32 have full entropy only with WiFi or Bluetooth enabled: always true while using SSH, but not
  necessarily when a key is generated.
- The library has not been reviewed by independent security experts.


## Examples

| Example | Description |
|---|---|
| [SSHShell](https://github.com/fdivitto/FabSSH/tree/main/examples/SSHShell) | Interactive SSH client on the serial console |
| [SSHExec](https://github.com/fdivitto/FabSSH/tree/main/examples/SSHExec) | Executes a command and prints the output |


## License

Copyright (c) 2019-2026 Fabrizio Di Vittorio. FabSSH is available under the [GPL v3](LICENSE) license.
Please contact fdivitto2013@gmail.com if you need a commercial license.
