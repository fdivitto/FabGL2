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
 * @brief This file contains the host key and private key classes: fabssh::HostKey and fabssh::PrivateKey.
 */


#include <stdint.h>
#include <stddef.h>

#include <string>
#include <vector>

#include "psa/crypto.h"


namespace fabssh {


/** @brief Type of a public or private key */
enum class KeyType : uint8_t {
  None,           /**< No key */
  Ed25519,        /**< ssh-ed25519 */
  ECDSA256,       /**< ecdsa-sha2-nistp256 */
  RSA,            /**< ssh-rsa (always used with SHA-2 signatures) */
};


/** @brief Returns the SSH name of a key type (for example "ssh-ed25519") */
char const * keyTypeName(KeyType type);


/** @brief Returns the fingerprint of an encoded public key, in the format of OpenSSH ("SHA256:...") */
std::string keyFingerprint(uint8_t const * blob, size_t size);


/**
 * @brief Public key of the server
 */
struct HostKey {
  KeyType              type = KeyType::None;   /**< Type of the key */
  std::vector<uint8_t> blob;                   /**< Public key, SSH encoding */

  /** @brief Fingerprint, in the format of OpenSSH: "SHA256:..." (compare with ssh-keygen -lf) */
  std::string fingerprint() const { return keyFingerprint(blob.data(), blob.size()); }

  /** @brief SSH name of the key type */
  char const * typeName() const   { return keyTypeName(type); }

  bool operator==(HostKey const & other) const { return type == other.type && blob == other.blob; }
};


/** @brief Result of PrivateKey::load() */
enum class KeyError {
  None,           /**< Key loaded */
  Format,         /**< Unknown format or malformed key */
  Passphrase,     /**< The passphrase is missing or wrong */
  Unsupported,    /**< Key type, size or encryption not supported */
  Memory,         /**< Not enough memory */
};


/**
 * @brief Private key, for the public key authentication
 *
 * Supports Ed25519, ECDSA (nistp256) and RSA (2048 to 4096 bit) keys.
 *
 * Example:
 *
 *     fabssh::PrivateKey key;
 *     key.generate();                                      // new Ed25519 key
 *     printf("%s\n", key.publicKey("esp32").c_str());      // line to add to ~/.ssh/authorized_keys
 *     std::string pem = key.save("esp32");                 // to be stored, then key.load(pem.c_str())
 */
class PrivateKey {

public:

  PrivateKey();
  ~PrivateKey();

  PrivateKey(PrivateKey const &) = delete;
  PrivateKey & operator=(PrivateKey const &) = delete;

  /**
   * @brief Loads a private key from text
   *
   * Formats: OpenSSH ("BEGIN OPENSSH PRIVATE KEY"), PEM PKCS#1 ("BEGIN RSA PRIVATE KEY"), SEC1 ("BEGIN EC PRIVATE KEY")
   * and PKCS#8 ("BEGIN PRIVATE KEY", "BEGIN ENCRYPTED PRIVATE KEY").
   * Keys in OpenSSH format protected by a passphrase are not supported: KeyError::Unsupported is returned.
   *
   * @param text Content of the key file, zero terminated
   * @param passphrase Passphrase of an encrypted PEM key, or nullptr
   *
   * @return KeyError::None on success
   */
  KeyError load(char const * text, char const * passphrase = nullptr);

  /**
   * @brief Generates a new Ed25519 key
   *
   * The random generator of the ESP32 needs WiFi or Bluetooth enabled to have full entropy.
   */
  bool generate();

  /**
   * @brief Exports the key in OpenSSH format, without passphrase. Only Ed25519 keys.
   *
   * @return Text of the key file, empty on error
   */
  std::string save(char const * comment = "") const;

  /** @brief Returns the public key, as a line of the authorized_keys file */
  std::string publicKey(char const * comment = "") const;

  /** @brief Fingerprint of the public key, in the format of OpenSSH ("SHA256:...") */
  std::string fingerprint() const { return keyFingerprint(m_blob.data(), m_blob.size()); }

  /** @brief Type of the key, KeyType::None when no key is loaded */
  KeyType type() const { return m_type; }

  /** @brief Determines whether a key is loaded */
  bool valid() const { return m_type != KeyType::None; }

  /** @brief Removes the key from memory */
  void clear();

  /** @brief Public key, SSH encoding */
  std::vector<uint8_t> const & publicBlob() const { return m_blob; }

  /**
   * @brief Signs a message
   *
   * @param algorithm Signature algorithm: "ssh-ed25519", "ecdsa-sha2-nistp256", "rsa-sha2-256" or "rsa-sha2-512"
   * @param signature SSH encoding of the signature
   */
  bool sign(char const * algorithm, void const * message, size_t length, std::vector<uint8_t> & signature) const;

private:

  KeyError loadOpenSSH(char const * text);
  KeyError loadPEM(char const * text, char const * passphrase);
  KeyError setPSAKey();
  bool setEd25519(uint8_t const seed[32]);

  KeyType              m_type;
  std::vector<uint8_t> m_blob;       // public key
  uint8_t              m_seed[32];   // Ed25519
  psa_key_id_t         m_key;        // ECDSA, RSA
};


} // end of namespace
