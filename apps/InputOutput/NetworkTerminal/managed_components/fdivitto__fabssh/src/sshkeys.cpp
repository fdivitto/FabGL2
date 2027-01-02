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


#include <string.h>

#include "mbedtls/base64.h"
#include "mbedtls/pk.h"
#include "mbedtls/platform_util.h"

#include "sshkeys.h"
#include "sshbuffer.h"
#include "sshcrypto.h"
#include "ed25519.h"


namespace fabssh {


static char const * OPENSSH_BEGIN = "-----BEGIN OPENSSH PRIVATE KEY-----";
static char const * OPENSSH_END   = "-----END OPENSSH PRIVATE KEY-----";


char const * keyTypeName(KeyType type)
{
  switch (type) {
    case KeyType::Ed25519:
      return "ssh-ed25519";
    case KeyType::ECDSA256:
      return "ecdsa-sha2-nistp256";
    case KeyType::RSA:
      return "ssh-rsa";
    default:
      return "";
  }
}


static std::string toBase64(uint8_t const * data, size_t size)
{
  std::string r((size + 2) / 3 * 4 + 1, 0);
  size_t len = 0;
  if (mbedtls_base64_encode((unsigned char *) &r[0], r.size(), &len, data, size) != 0)
    len = 0;
  r.resize(len);
  return r;
}


std::string keyFingerprint(uint8_t const * blob, size_t size)
{
  SHA256 sha;
  uint8_t hash[32];
  sha.update(blob, size);
  if (size == 0 || !sha.finish(hash))
    return "";
  auto text = toBase64(hash, sizeof(hash));
  while (!text.empty() && text.back() == '=')
    text.pop_back();
  return "SHA256:" + text;
}


PrivateKey::PrivateKey()
  : m_type(KeyType::None),
    m_key(0)
{
  memset(m_seed, 0, sizeof(m_seed));
}


PrivateKey::~PrivateKey()
{
  clear();
}


void PrivateKey::clear()
{
  if (m_key)
    psa_destroy_key(m_key);
  mbedtls_platform_zeroize(m_seed, sizeof(m_seed));
  m_key  = 0;
  m_type = KeyType::None;
  m_blob.clear();
}


bool PrivateKey::setEd25519(uint8_t const seed[32])
{
  uint8_t pk[32];
  if (!ed25519PublicKey(seed, pk))
    return false;
  Buffer blob;
  blob.putString(keyTypeName(KeyType::Ed25519));
  blob.putString(pk, sizeof(pk));
  if (!blob.ok())
    return false;
  memcpy(m_seed, seed, 32);
  m_blob.assign(blob.data(), blob.data() + blob.size());
  m_type = KeyType::Ed25519;
  return true;
}


bool PrivateKey::generate()
{
  clear();
  uint8_t seed[32];
  bool ok = randomBytes(seed, sizeof(seed)) && setEd25519(seed);
  mbedtls_platform_zeroize(seed, sizeof(seed));
  return ok;
}


KeyError PrivateKey::load(char const * text, char const * passphrase)
{
  clear();
  if (!text)
    return KeyError::Format;
  if (psa_crypto_init() != PSA_SUCCESS)
    return KeyError::Memory;
  auto err = strstr(text, OPENSSH_BEGIN) ? loadOpenSSH(text) : loadPEM(text, passphrase);
  if (err != KeyError::None)
    clear();
  return err;
}


// decodes the base64 text up to end, ignoring spaces and line ends
static bool decodeBase64(char const * text, char const * end, Buffer & out)
{
  Buffer clean;
  if (!clean.reserve(end - text) || !out.resize((end - text) * 3 / 4 + 3))
    return false;
  for (; text < end; ++text)
    if (*text > ' ')
      clean.putU8(*text);
  size_t len = 0;
  if (mbedtls_base64_decode(out.data(), out.size(), &len, clean.data(), clean.size()) != 0)
    return false;
  return out.resize(len);
}


// value mod (prime - 1), big endian. Used for the CRT exponents, which are missing in the OpenSSH format.
static bool modMinusOne(Slice value, Slice prime, Buffer & out)
{
  size_t n = prime.size;
  Buffer mod, tmp;
  if (n == 0 || !mod.resize(n) || !tmp.resize(n + 1) || !out.resize(n))
    return false;
  memcpy(mod.data(), prime.data, n);
  mod.data()[n - 1] &= 0xfe;                    // prime is odd
  auto rem = tmp.data();                        // one more byte, for the shift
  memset(rem, 0, n + 1);
  for (size_t i = 0; i < value.size * 8; ++i) {
    unsigned carry = (value.data[i >> 3] >> (7 - (i & 7))) & 1;
    for (size_t k = n + 1; k-- > 0; ) {
      unsigned v = (rem[k] << 1) | carry;
      rem[k] = (uint8_t) v;
      carry  = v >> 8;
    }
    // conditional subtraction, without branches on the value
    unsigned borrow = 0;
    for (size_t k = n; k-- > 0; )
      borrow = ((unsigned) rem[k + 1] - mod.data()[k] - borrow) >> 8 & 1;
    borrow = ((unsigned) rem[0] - borrow) >> 8 & 1;
    uint8_t mask = (uint8_t)(borrow - 1);       // 0xff = subtract
    borrow = 0;
    for (size_t k = n; k-- > 0; ) {
      unsigned v = (unsigned) rem[k + 1] - (mod.data()[k] & mask) - borrow;
      rem[k + 1] = (uint8_t) v;
      borrow     = v >> 8 & 1;
    }
    rem[0] = (uint8_t)(rem[0] - borrow);
  }
  memcpy(out.data(), rem + 1, n);
  return true;
}


static void putDER(Buffer & out, uint8_t tag, uint8_t const * data, size_t size, bool integer)
{
  while (integer && size > 1 && *data == 0) {
    ++data;
    --size;
  }
  bool pad = integer && (size == 0 || (*data & 0x80));
  size_t len = size + (pad ? 1 : 0);
  out.putU8(tag);
  if (len >= 0x100) {
    out.putU8(0x82);
    out.putU8((uint8_t)(len >> 8));
  } else if (len >= 0x80)
    out.putU8(0x81);
  out.putU8((uint8_t) len);
  if (pad)
    out.putU8(0);
  out.put(data, size);
}


static psa_status_t importKeyPair(psa_key_type_t type, psa_algorithm_t alg, uint8_t const * data, size_t size, psa_key_id_t * id)
{
  psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_MESSAGE);
  psa_set_key_algorithm(&attr, alg);
  psa_set_key_type(&attr, type);
  return psa_import_key(&attr, data, size, id);
}


static KeyError keyErrorFromPSA(psa_status_t status)
{
  switch (status) {
    case PSA_SUCCESS:
      return KeyError::None;
    case PSA_ERROR_INSUFFICIENT_MEMORY:
      return KeyError::Memory;
    case PSA_ERROR_NOT_SUPPORTED:
      return KeyError::Unsupported;
    default:
      return KeyError::Format;
  }
}


// PROTOCOL.key of OpenSSH
KeyError PrivateKey::loadOpenSSH(char const * text)
{
  auto begin = strstr(text, OPENSSH_BEGIN) + strlen(OPENSSH_BEGIN);
  auto end   = strstr(begin, OPENSSH_END);
  Buffer bin;
  if (!end || !decodeBase64(begin, end, bin))
    return bin.ok() ? KeyError::Format : KeyError::Memory;

  static const char MAGIC[] = "openssh-key-v1";
  Reader r(bin.data(), bin.size());
  auto magic = r.getBytes(sizeof(MAGIC));
  if (!r.ok() || memcmp(magic.data, MAGIC, sizeof(MAGIC)) != 0)
    return KeyError::Format;
  auto cipher = r.getString();
  r.getString();                 // kdf name
  r.getString();                 // kdf options
  uint32_t count = r.getU32();
  r.getString();                 // public key
  auto priv = r.getString();
  if (!r.ok())
    return KeyError::Format;
  if (!cipher.equals("none") || count != 1)
    return KeyError::Unsupported;

  Reader p(priv);
  uint32_t check1 = p.getU32();
  uint32_t check2 = p.getU32();
  if (!p.ok() || check1 != check2)
    return KeyError::Format;
  auto name = p.getString();

  if (name.equals("ssh-ed25519")) {
    p.getString();               // public key
    auto sk = p.getString();     // seed + public key
    if (!p.ok() || sk.size != 64)
      return KeyError::Format;
    return setEd25519(sk.data) ? KeyError::None : KeyError::Memory;
  }

  if (name.equals("ecdsa-sha2-nistp256")) {
    p.getString();               // curve
    p.getString();               // public key
    auto d = p.getMPInt();
    if (!p.ok() || d.size > 32)
      return KeyError::Format;
    uint8_t raw[32] = { 0 };
    if (d.size)
      memcpy(raw + 32 - d.size, d.data, d.size);
    auto status = importKeyPair(PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1), PSA_ALG_ECDSA(PSA_ALG_SHA_256), raw, sizeof(raw), &m_key);
    mbedtls_platform_zeroize(raw, sizeof(raw));
    return status == PSA_SUCCESS ? setPSAKey() : keyErrorFromPSA(status);
  }

  if (name.equals("ssh-rsa")) {
    auto n    = p.getMPInt();
    auto e    = p.getMPInt();
    auto d    = p.getMPInt();
    auto iqmp = p.getMPInt();
    auto pp   = p.getMPInt();
    auto qq   = p.getMPInt();
    if (!p.ok())
      return KeyError::Format;
    if (n.size < 256 || n.size > 512)
      return KeyError::Unsupported;
    // PKCS#1 RSAPrivateKey
    Buffer dp, dq, ints, der;
    if (!modMinusOne(d, pp, dp) || !modMinusOne(d, qq, dq))
      return KeyError::Memory;
    uint8_t version = 0;
    putDER(ints, 0x02, &version, 1, true);
    for (auto v : { n, e, d, pp, qq, Slice { dp.data(), dp.size() }, Slice { dq.data(), dq.size() }, iqmp })
      putDER(ints, 0x02, v.data, v.size, true);
    putDER(der, 0x30, ints.data(), ints.size(), false);
    if (!ints.ok() || !der.ok())
      return KeyError::Memory;
    auto status = importKeyPair(PSA_KEY_TYPE_RSA_KEY_PAIR, PSA_ALG_RSA_PKCS1V15_SIGN(PSA_ALG_ANY_HASH), der.data(), der.size(), &m_key);
    return status == PSA_SUCCESS ? setPSAKey() : keyErrorFromPSA(status);
  }

  return KeyError::Unsupported;
}


KeyError PrivateKey::loadPEM(char const * text, char const * passphrase)
{
  // Ed25519 in PKCS#8 (RFC 8410), unknown to mbedTLS
  static char const * PKCS8_BEGIN = "-----BEGIN PRIVATE KEY-----";
  static char const * PKCS8_END   = "-----END PRIVATE KEY-----";
  static const uint8_t ED25519_PREFIX[16] = { 0x30, 0x2e, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, 0x70, 0x04, 0x22, 0x04, 0x20 };
  auto begin = strstr(text, PKCS8_BEGIN);
  if (begin) {
    begin += strlen(PKCS8_BEGIN);
    auto end = strstr(begin, PKCS8_END);
    Buffer der;
    if (end && decodeBase64(begin, end, der) && der.size() == 48 && memcmp(der.data(), ED25519_PREFIX, 16) == 0)
      return setEd25519(der.data() + 16) ? KeyError::None : KeyError::Memory;
  }

  mbedtls_pk_context pk;
  mbedtls_pk_init(&pk);
  size_t passLen = passphrase ? strlen(passphrase) : 0;
  int r = mbedtls_pk_parse_key(&pk, (unsigned char const *) text, strlen(text) + 1, passLen ? (unsigned char const *) passphrase : nullptr, passLen);
  auto err = KeyError::None;
  if (r != 0) {
    if (r == MBEDTLS_ERR_PK_PASSWORD_REQUIRED || r == MBEDTLS_ERR_PK_PASSWORD_MISMATCH)
      err = KeyError::Passphrase;
    else if (r == MBEDTLS_ERR_PK_UNKNOWN_PK_ALG || r == MBEDTLS_ERR_PK_UNKNOWN_NAMED_CURVE || r == MBEDTLS_ERR_PK_FEATURE_UNAVAILABLE)
      err = KeyError::Unsupported;
    else
      err = KeyError::Format;
  } else {
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    if (mbedtls_pk_get_psa_attributes(&pk, PSA_KEY_USAGE_SIGN_MESSAGE, &attr) != 0) {
      err = KeyError::Unsupported;
    } else {
      bool rsa = PSA_KEY_TYPE_IS_RSA(psa_get_key_type(&attr));
      psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_MESSAGE);
      psa_set_key_algorithm(&attr, rsa ? PSA_ALG_RSA_PKCS1V15_SIGN(PSA_ALG_ANY_HASH) : PSA_ALG_ECDSA(PSA_ALG_SHA_256));
      if (mbedtls_pk_import_into_psa(&pk, &attr, &m_key) != 0)
        err = KeyError::Unsupported;
    }
  }
  mbedtls_pk_free(&pk);
  return err == KeyError::None ? setPSAKey() : err;
}


// reads a DER header, returns the content
static Slice getDER(Reader & r, uint8_t tag)
{
  if (r.getU8() != tag)
    return Slice();
  size_t len = r.getU8();
  if (len & 0x80) {
    int bytes = len & 0x7f;
    len = 0;
    while (bytes-- > 0)
      len = (len << 8) | r.getU8();
  }
  return r.getBytes(len);
}


// sets type and public key, from m_key
KeyError PrivateKey::setPSAKey()
{
  psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
  if (psa_get_key_attributes(m_key, &attr) != PSA_SUCCESS)
    return KeyError::Format;
  auto type = psa_get_key_type(&attr);
  auto bits = psa_get_key_bits(&attr);
  psa_reset_key_attributes(&attr);

  Buffer pub, blob;
  size_t len = 0;
  if (!pub.resize(PSA_EXPORT_PUBLIC_KEY_MAX_SIZE))
    return KeyError::Memory;
  if (psa_export_public_key(m_key, pub.data(), pub.size(), &len) != PSA_SUCCESS)
    return KeyError::Format;

  if (type == PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1) && bits == 256) {
    m_type = KeyType::ECDSA256;
    blob.putString(keyTypeName(m_type));
    blob.putString("nistp256");
    blob.putString(pub.data(), len);
  } else if (type == PSA_KEY_TYPE_RSA_KEY_PAIR && bits >= 2048 && bits <= 4096) {
    m_type = KeyType::RSA;
    Reader seq(pub.data(), len);
    Reader ints(getDER(seq, 0x30));
    auto n = getDER(ints, 0x02);
    auto e = getDER(ints, 0x02);
    if (!ints.ok() || n.size == 0 || e.size == 0)
      return KeyError::Format;
    blob.putString(keyTypeName(m_type));
    blob.putMPInt(e.data, e.size);
    blob.putMPInt(n.data, n.size);
  } else {
    return KeyError::Unsupported;
  }

  if (!blob.ok())
    return KeyError::Memory;
  m_blob.assign(blob.data(), blob.data() + blob.size());
  return KeyError::None;
}


std::string PrivateKey::publicKey(char const * comment) const
{
  if (!valid())
    return "";
  std::string r = keyTypeName(m_type);
  r += ' ';
  r += toBase64(m_blob.data(), m_blob.size());
  if (comment && *comment) {
    r += ' ';
    r += comment;
  }
  return r;
}


std::string PrivateKey::save(char const * comment) const
{
  if (m_type != KeyType::Ed25519)
    return "";

  Buffer priv, bin;
  uint32_t check;
  if (!randomBytes(&check, sizeof(check)))
    return "";
  priv.putU32(check);
  priv.putU32(check);
  priv.put(m_blob.data(), m_blob.size());      // type and public key
  uint8_t sk[64];
  memcpy(sk, m_seed, 32);
  memcpy(sk + 32, m_blob.data() + m_blob.size() - 32, 32);
  priv.putString(sk, sizeof(sk));
  mbedtls_platform_zeroize(sk, sizeof(sk));
  priv.putString(comment ? comment : "");
  for (uint8_t i = 1; priv.ok() && (priv.size() & 7); ++i)
    priv.putU8(i);

  bin.put("openssh-key-v1", 15);
  bin.putString("none");
  bin.putString("none");
  bin.putString("");
  bin.putU32(1);
  bin.putString(m_blob.data(), m_blob.size());
  bin.putString(priv);
  if (!priv.ok() || !bin.ok())
    return "";

  auto b64 = toBase64(bin.data(), bin.size());
  std::string r = OPENSSH_BEGIN;
  r += '\n';
  for (size_t i = 0; i < b64.size(); i += 70) {
    r.append(b64, i, 70);
    r += '\n';
  }
  r += OPENSSH_END;
  r += '\n';
  mbedtls_platform_zeroize(&b64[0], b64.size());
  return r;
}


bool PrivateKey::sign(char const * algorithm, void const * message, size_t length, std::vector<uint8_t> & signature) const
{
  Buffer out;
  out.putString(algorithm);

  if (m_type == KeyType::Ed25519 && strcmp(algorithm, "ssh-ed25519") == 0) {
    uint8_t sig[64];
    if (!ed25519Sign(m_seed, m_blob.data() + m_blob.size() - 32, message, length, sig))
      return false;
    out.putString(sig, sizeof(sig));

  } else if (m_type == KeyType::ECDSA256 && strcmp(algorithm, "ecdsa-sha2-nistp256") == 0) {
    uint8_t sig[64];
    size_t len = 0;
    if (psa_sign_message(m_key, PSA_ALG_ECDSA(PSA_ALG_SHA_256), (uint8_t const *) message, length, sig, sizeof(sig), &len) != PSA_SUCCESS || len != 64)
      return false;
    Buffer rs;
    rs.putMPInt(sig, 32);
    rs.putMPInt(sig + 32, 32);
    out.putString(rs);

  } else if (m_type == KeyType::RSA && (strcmp(algorithm, "rsa-sha2-256") == 0 || strcmp(algorithm, "rsa-sha2-512") == 0)) {
    Buffer sig;
    size_t len = 0;
    auto alg = PSA_ALG_RSA_PKCS1V15_SIGN(strcmp(algorithm, "rsa-sha2-512") == 0 ? PSA_ALG_SHA_512 : PSA_ALG_SHA_256);
    if (!sig.resize(512) || psa_sign_message(m_key, alg, (uint8_t const *) message, length, sig.data(), sig.size(), &len) != PSA_SUCCESS)
      return false;
    out.putString(sig.data(), len);

  } else
    return false;

  if (!out.ok())
    return false;
  signature.assign(out.data(), out.data() + out.size());
  return true;
}


} // end of namespace
