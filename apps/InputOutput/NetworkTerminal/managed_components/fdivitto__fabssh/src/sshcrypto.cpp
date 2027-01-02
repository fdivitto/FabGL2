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


#include <stdio.h>

#include "sshcrypto.h"
#include "ed25519.h"


namespace fabssh {


bool randomBytes(void * out, size_t len)
{
  return psa_crypto_init() == PSA_SUCCESS && psa_generate_random((uint8_t *) out, len) == PSA_SUCCESS;
}


///////////////////////////////////////////////////////////////////////////////////
// Algorithm lists


bool listContains(Slice list, char const * name)
{
  size_t nameLen = strlen(name);
  size_t pos = 0;
  while (pos <= list.size) {
    size_t end = pos;
    while (end < list.size && list.data[end] != ',')
      ++end;
    if (end - pos == nameLen && nameLen > 0 && memcmp(list.data + pos, name, nameLen) == 0)
      return true;
    pos = end + 1;
  }
  return false;
}


Slice negotiate(char const * client, Slice server)
{
  while (*client) {
    size_t len = strcspn(client, ",");
    char name[64];
    if (len < sizeof(name)) {
      memcpy(name, client, len);
      name[len] = 0;
      if (listContains(server, name)) {
        Slice r;
        r.data = (uint8_t const *) client;
        r.size = len;
        return r;
      }
    }
    client += len;
    if (*client == ',')
      ++client;
  }
  return Slice();
}


static const CipherInfo CIPHERS[] = {
  { "aes128-ctr",             16, 16, false },
  { "aes256-ctr",             32, 16, false },
  #ifdef PSA_WANT_ALG_GCM
  { "aes128-gcm@openssh.com", 16, 12, true  },
  { "aes256-gcm@openssh.com", 32, 12, true  },
  #endif
};

static const MacInfo MACS[] = {
  { "hmac-sha2-256-etm@openssh.com", 32, true,  false },
  { "hmac-sha2-512-etm@openssh.com", 64, true,  true  },
  { "hmac-sha2-256",                 32, false, false },
  { "hmac-sha2-512",                 64, false, true  },
};


char const * cipherAlgorithms()
{
  return "aes128-ctr,aes256-ctr"
         #ifdef PSA_WANT_ALG_GCM
         ",aes128-gcm@openssh.com,aes256-gcm@openssh.com"
         #endif
         ;
}


char const * macAlgorithms()
{
  return "hmac-sha2-256-etm@openssh.com,hmac-sha2-512-etm@openssh.com,hmac-sha2-256,hmac-sha2-512";
}


char const * hostKeyAlgorithms()
{
  return "ssh-ed25519,ecdsa-sha2-nistp256,rsa-sha2-512,rsa-sha2-256";
}


CipherInfo const * findCipher(Slice name)
{
  for (auto & c : CIPHERS)
    if (name.equals(c.name))
      return &c;
  return nullptr;
}


MacInfo const * findMac(Slice name)
{
  for (auto & m : MACS)
    if (name.equals(m.name))
      return &m;
  return nullptr;
}


///////////////////////////////////////////////////////////////////////////////////
// SHA256


SHA256::SHA256()
{
  m_op = psa_hash_operation_init();
  m_ok = psa_crypto_init() == PSA_SUCCESS && psa_hash_setup(&m_op, PSA_ALG_SHA_256) == PSA_SUCCESS;
}


SHA256::~SHA256()
{
  psa_hash_abort(&m_op);
}


void SHA256::update(void const * data, size_t len)
{
  if (len > 0)
    m_ok = m_ok && psa_hash_update(&m_op, (uint8_t const *) data, len) == PSA_SUCCESS;
}


void SHA256::updateString(void const * data, size_t len)
{
  uint8_t b[4] = { (uint8_t)(len >> 24), (uint8_t)(len >> 16), (uint8_t)(len >> 8), (uint8_t) len };
  update(b, 4);
  update(data, len);
}


bool SHA256::finish(uint8_t out[32])
{
  size_t len = 0;
  m_ok = m_ok && psa_hash_finish(&m_op, out, 32, &len) == PSA_SUCCESS && len == 32;
  return m_ok;
}


///////////////////////////////////////////////////////////////////////////////////
// KeyExchange


char const * KeyExchange::algorithms()
{
  return
         #ifdef PSA_WANT_ECC_MONTGOMERY_255
         "curve25519-sha256,curve25519-sha256@libssh.org,"
         #endif
         "ecdh-sha2-nistp256";
}


bool KeyExchange::supported(Slice name)
{
  return name.size > 0 && listContains(Slice { (uint8_t const *) algorithms(), strlen(algorithms()) }, name.str().c_str());
}


void KeyExchange::reset()
{
  if (m_key)
    psa_destroy_key(m_key);
  m_key        = 0;
  m_publicSize = 0;
}


bool KeyExchange::begin(Slice name)
{
  reset();
  if (!supported(name) || psa_crypto_init() != PSA_SUCCESS)
    return false;
  m_x25519 = !name.equals("ecdh-sha2-nistp256");
  psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_DERIVE);
  psa_set_key_algorithm(&attr, PSA_ALG_ECDH);
  psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_KEY_PAIR(m_x25519 ? PSA_ECC_FAMILY_MONTGOMERY : PSA_ECC_FAMILY_SECP_R1));
  psa_set_key_bits(&attr, m_x25519 ? 255 : 256);
  return psa_generate_key(&attr, &m_key) == PSA_SUCCESS &&
         psa_export_public_key(m_key, m_public, sizeof(m_public), &m_publicSize) == PSA_SUCCESS;
}


bool KeyExchange::agree(Slice peer, uint8_t secret[32])
{
  size_t len = 0;
  if (!m_key || peer.size != m_publicSize ||
      psa_raw_key_agreement(PSA_ALG_ECDH, m_key, peer.data, peer.size, secret, 32, &len) != PSA_SUCCESS || len != 32)
    return false;
  // an X25519 key of small order gives zero (RFC 8731, section 3)
  uint8_t any = 0;
  for (int i = 0; i < 32; ++i)
    any |= secret[i];
  return any != 0;
}


///////////////////////////////////////////////////////////////////////////////////
// PacketCipher


bool PacketCipher::begin(CipherInfo const * cipher, MacInfo const * mac, bool encrypt, uint8_t const * key, uint8_t const * iv, uint8_t const * macKey)
{
  reset();

  psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_usage_flags(&attr, encrypt ? PSA_KEY_USAGE_ENCRYPT : PSA_KEY_USAGE_DECRYPT);
  psa_set_key_algorithm(&attr, cipher->gcm ? PSA_ALG_GCM : PSA_ALG_CTR);
  psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
  psa_set_key_bits(&attr, cipher->keySize * 8);
  if (psa_import_key(&attr, key, cipher->keySize, &m_key) != PSA_SUCCESS)
    return false;

  if (cipher->gcm) {
    memcpy(m_nonce, iv, sizeof(m_nonce));
  } else {
    // a single operation goes on for all the packets
    auto r = encrypt ? psa_cipher_encrypt_setup(&m_op, m_key, PSA_ALG_CTR) : psa_cipher_decrypt_setup(&m_op, m_key, PSA_ALG_CTR);
    if (r != PSA_SUCCESS || psa_cipher_set_iv(&m_op, iv, cipher->ivSize) != PSA_SUCCESS)
      return false;
    psa_key_attributes_t macAttr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_usage_flags(&macAttr, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&macAttr, PSA_ALG_HMAC(mac->sha512 ? PSA_ALG_SHA_512 : PSA_ALG_SHA_256));
    psa_set_key_type(&macAttr, PSA_KEY_TYPE_HMAC);
    psa_set_key_bits(&macAttr, mac->size * 8);
    if (psa_import_key(&macAttr, macKey, mac->size, &m_macKey) != PSA_SUCCESS)
      return false;
  }

  m_cipher = cipher;
  m_mac    = mac;
  return true;
}


void PacketCipher::reset()
{
  psa_cipher_abort(&m_op);
  if (m_key)
    psa_destroy_key(m_key);
  if (m_macKey)
    psa_destroy_key(m_macKey);
  m_key    = 0;
  m_macKey = 0;
  m_cipher = nullptr;
  m_mac    = nullptr;
}


bool PacketCipher::crypt(uint8_t * data, size_t size)
{
  // CTR is a stream cipher: always gives as many bytes as received. The length is always a multiple of the block.
  size_t len = 0;
  return size == 0 || (psa_cipher_update(&m_op, data, size, data, size, &len) == PSA_SUCCESS && len == size);
}


bool PacketCipher::mac(uint32_t sequence, uint8_t const * packet, size_t size, uint8_t * out)
{
  uint8_t seq[4] = { (uint8_t)(sequence >> 24), (uint8_t)(sequence >> 16), (uint8_t)(sequence >> 8), (uint8_t) sequence };
  size_t len = 0;
  psa_mac_operation_t op = PSA_MAC_OPERATION_INIT;
  bool ok = psa_mac_sign_setup(&op, m_macKey, PSA_ALG_HMAC(m_mac->sha512 ? PSA_ALG_SHA_512 : PSA_ALG_SHA_256)) == PSA_SUCCESS &&
            psa_mac_update(&op, seq, 4) == PSA_SUCCESS &&
            psa_mac_update(&op, packet, size) == PSA_SUCCESS &&
            psa_mac_sign_finish(&op, out, m_mac->size, &len) == PSA_SUCCESS;
  if (!ok)
    psa_mac_abort(&op);
  return ok;
}


// 32 bit fixed field, 64 bit invocation counter (RFC 5647)
void PacketCipher::nextNonce()
{
  for (int i = 11; i >= 4; --i)
    if (++m_nonce[i] != 0)
      break;
}


bool PacketCipher::seal(uint32_t sequence, uint8_t * packet, size_t size)
{
  if (!m_cipher)
    return true;
  if (m_cipher->gcm) {
    size_t len = 0;
    bool ok = psa_aead_encrypt(m_key, PSA_ALG_GCM, m_nonce, 12, packet, 4, packet + 4, size - 4, packet + 4, size - 4 + 16, &len) == PSA_SUCCESS;
    nextNonce();
    return ok && len == size - 4 + 16;
  }
  if (m_mac->etm)
    return crypt(packet + 4, size - 4) && mac(sequence, packet, size, packet + size);
  return mac(sequence, packet, size, packet + size) && crypt(packet, size);
}


bool PacketCipher::openFirstBlock(uint8_t * packet)
{
  return crypt(packet, blockSize());
}


bool PacketCipher::open(uint32_t sequence, uint8_t * packet, size_t size)
{
  if (!m_cipher)
    return true;
  if (m_cipher->gcm) {
    size_t len = 0;
    bool ok = psa_aead_decrypt(m_key, PSA_ALG_GCM, m_nonce, 12, packet, 4, packet + 4, size - 4 + 16, packet + 4, size - 4, &len) == PSA_SUCCESS;
    nextNonce();
    return ok && len == size - 4;
  }
  uint8_t tag[MAX_MAC_SIZE];
  if (m_mac->etm)
    return mac(sequence, packet, size, tag) && equalCT(tag, packet + size, m_mac->size) && crypt(packet + 4, size - 4);
  return crypt(packet + blockSize(), size - blockSize()) && mac(sequence, packet, size, tag) && equalCT(tag, packet + size, m_mac->size);
}


///////////////////////////////////////////////////////////////////////////////////
// Host key signatures


KeyType publicKeyType(Slice blob)
{
  Reader r(blob);
  auto name = r.getString();
  for (auto type : { KeyType::Ed25519, KeyType::ECDSA256, KeyType::RSA })
    if (name.equals(keyTypeName(type)))
      return type;
  return KeyType::None;
}


// DER INTEGER, from a positive number without leading zeros
static void putDERInteger(Buffer & out, Slice value)
{
  size_t len = value.size + (value.size == 0 || (value.data[0] & 0x80) ? 1 : 0);
  out.putU8(0x02);
  if (len >= 0x100) {
    out.putU8(0x82);
    out.putU8((uint8_t)(len >> 8));
  } else if (len >= 0x80)
    out.putU8(0x81);
  out.putU8((uint8_t) len);
  if (len > value.size)
    out.putU8(0);
  out.put(value.data, value.size);
}


static bool verifyPSA(psa_key_type_t type, psa_algorithm_t alg, uint8_t const * key, size_t keySize,
                      void const * message, size_t length, uint8_t const * signature, size_t signatureSize)
{
  psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_VERIFY_MESSAGE);
  psa_set_key_algorithm(&attr, alg);
  psa_set_key_type(&attr, type);
  psa_key_id_t id = 0;
  if (psa_crypto_init() != PSA_SUCCESS || psa_import_key(&attr, key, keySize, &id) != PSA_SUCCESS)
    return false;
  bool ok = psa_verify_message(id, alg, (uint8_t const *) message, length, signature, signatureSize) == PSA_SUCCESS;
  psa_destroy_key(id);
  return ok;
}


bool verifySignature(Slice algorithm, Slice publicKey, Slice signature, void const * message, size_t length)
{
  Reader key(publicKey);
  Reader sig(signature);
  auto keyName = key.getString();
  auto sigName = sig.getString();
  auto sigData = sig.getString();
  if (!sig.ok() || sigName.size != algorithm.size || memcmp(sigName.data, algorithm.data, algorithm.size) != 0)
    return false;

  if (algorithm.equals("ssh-ed25519")) {
    auto pk = key.getString();
    return key.ok() && keyName.equals("ssh-ed25519") && pk.size == ED25519_PUBLICKEY_SIZE && sigData.size == ED25519_SIGNATURE_SIZE &&
           ed25519Verify(pk.data, message, length, sigData.data);
  }

  if (algorithm.equals("ecdsa-sha2-nistp256")) {
    auto curve = key.getString();
    auto q     = key.getString();
    Reader rs(sigData);
    auto r = rs.getMPInt();
    auto s = rs.getMPInt();
    if (!key.ok() || !rs.ok() || !keyName.equals("ecdsa-sha2-nistp256") || !curve.equals("nistp256") || r.size > 32 || s.size > 32)
      return false;
    uint8_t raw[64] = { 0 };
    if (r.size)
      memcpy(raw + 32 - r.size, r.data, r.size);
    if (s.size)
      memcpy(raw + 64 - s.size, s.data, s.size);
    return verifyPSA(PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1), PSA_ALG_ECDSA(PSA_ALG_SHA_256), q.data, q.size,
                     message, length, raw, sizeof(raw));
  }

  bool sha512 = algorithm.equals("rsa-sha2-512");
  if (sha512 || algorithm.equals("rsa-sha2-256")) {
    auto e = key.getMPInt();
    auto n = key.getMPInt();
    // from 2048 to 4096 bit
    if (!key.ok() || !keyName.equals("ssh-rsa") || n.size < 256 || n.size > 512 || e.size == 0 || e.size > 8 || sigData.size > n.size)
      return false;
    Buffer ints, der;
    putDERInteger(ints, n);
    putDERInteger(ints, e);
    der.putU8(0x30);
    der.putU8(0x82);
    der.putU8((uint8_t)(ints.size() >> 8));
    der.putU8((uint8_t) ints.size());
    der.put(ints.data(), ints.size());
    // the signature must be as long as the modulus
    Buffer raw;
    if (!raw.resize(n.size) || !ints.ok() || !der.ok())
      return false;
    memset(raw.data(), 0, n.size);
    memcpy(raw.data() + n.size - sigData.size, sigData.data, sigData.size);
    return verifyPSA(PSA_KEY_TYPE_RSA_PUBLIC_KEY, PSA_ALG_RSA_PKCS1V15_SIGN(sha512 ? PSA_ALG_SHA_512 : PSA_ALG_SHA_256), der.data(), der.size(),
                     message, length, raw.data(), raw.size());
  }

  return false;
}


} // end of namespace
