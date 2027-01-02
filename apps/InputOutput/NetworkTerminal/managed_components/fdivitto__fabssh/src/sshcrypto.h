/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabSSH is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabSSH is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabSSH.  If not, see <https://www.gnu.org/licenses/>.
 */


#pragma once


/**
 * @file
 *
 * @brief Internal: cryptography of the SSH transport, on top of the PSA API of mbedTLS
 */


#include <stdint.h>
#include <stddef.h>

#include "psa/crypto.h"

#include "sshbuffer.h"
#include "sshkeys.h"


namespace fabssh {


constexpr size_t MAX_MAC_SIZE = 64;


// SHA-256 of a sequence of blocks
class SHA256 {
public:
  SHA256();
  ~SHA256();
  void update(void const * data, size_t len);
  void updateString(void const * data, size_t len);     // with the 32 bit length
  bool finish(uint8_t out[32]);
private:
  psa_hash_operation_t m_op;
  bool                 m_ok;
};


// Ephemeral key of the key exchange
class KeyExchange {
public:
  ~KeyExchange() { reset(); }
  static char const * algorithms();
  static bool supported(Slice name);
  bool begin(Slice name);                               // generates the key
  uint8_t const * publicKey() const { return m_public; }
  size_t publicKeySize() const      { return m_publicSize; }
  bool agree(Slice peer, uint8_t secret[32]);           // secret is big endian (mpint)
  void reset();
private:
  psa_key_id_t m_key        = 0;
  bool         m_x25519     = false;
  uint8_t      m_public[65];
  size_t       m_publicSize = 0;
};


struct CipherInfo {
  char const * name;
  uint8_t      keySize;
  uint8_t      ivSize;
  bool         gcm;
};

struct MacInfo {
  char const * name;
  uint8_t      size;
  bool         etm;
  bool         sha512;
};

CipherInfo const * findCipher(Slice name);
MacInfo const * findMac(Slice name);
char const * cipherAlgorithms();
char const * macAlgorithms();


// Protects the packets of one direction
class PacketCipher {

public:

  PacketCipher() { }
  ~PacketCipher() { reset(); }

  PacketCipher(PacketCipher const &) = delete;
  PacketCipher & operator=(PacketCipher const &) = delete;

  // mac is not used by GCM ciphers
  bool begin(CipherInfo const * cipher, MacInfo const * mac, bool encrypt, uint8_t const * key, uint8_t const * iv, uint8_t const * macKey);
  void reset();

  bool active() const        { return m_cipher != nullptr; }
  bool gcm() const           { return m_cipher && m_cipher->gcm; }

  // the length of the packet isn't encrypted (GCM, encrypt-then-MAC)
  bool clearLength() const   { return !m_cipher || m_cipher->gcm || m_mac->etm; }
  size_t blockSize() const   { return m_cipher ? 16 : 8; }
  size_t tagSize() const     { return !m_cipher ? 0 : (m_cipher->gcm ? 16 : m_mac->size); }

  // packet = length + content (size bytes), followed by tagSize() bytes for the tag
  bool seal(uint32_t sequence, uint8_t * packet, size_t size);

  // only when clearLength() is false: decrypts the first block, to know the length
  bool openFirstBlock(uint8_t * packet);

  // checks and decrypts the packet (first block already decrypted when clearLength() is false)
  bool open(uint32_t sequence, uint8_t * packet, size_t size);

private:

  bool crypt(uint8_t * data, size_t size);
  bool mac(uint32_t sequence, uint8_t const * packet, size_t size, uint8_t * out);
  void nextNonce();

  CipherInfo const *     m_cipher = nullptr;
  MacInfo const *        m_mac    = nullptr;
  psa_key_id_t           m_key    = 0;
  psa_key_id_t           m_macKey = 0;
  psa_cipher_operation_t m_op     = PSA_CIPHER_OPERATION_INIT;
  uint8_t                m_nonce[12];
};


// Checks a signature made by the host key. algorithm is the negotiated one.
bool verifySignature(Slice algorithm, Slice publicKey, Slice signature, void const * message, size_t length);

// Type of a public key, KeyType::None when it isn't supported
KeyType publicKeyType(Slice blob);

char const * hostKeyAlgorithms();
bool randomBytes(void * out, size_t len);

// Searches name in a comma separated list
bool listContains(Slice list, char const * name);

// First name of the client list which is also in the server list
Slice negotiate(char const * client, Slice server);


} // end of namespace
