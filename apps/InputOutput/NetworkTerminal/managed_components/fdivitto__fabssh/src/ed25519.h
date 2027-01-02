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
 * @brief Internal: Ed25519 signatures (RFC 8032), not provided by mbedTLS
 */


#include <stdint.h>
#include <stddef.h>


namespace fabssh {


constexpr size_t ED25519_SEED_SIZE      = 32;
constexpr size_t ED25519_PUBLICKEY_SIZE = 32;
constexpr size_t ED25519_SIGNATURE_SIZE = 64;


// Public key of a private key (seed)
bool ed25519PublicKey(uint8_t const seed[32], uint8_t publicKey[32]);

// Constant time with regard to the seed
bool ed25519Sign(uint8_t const seed[32], uint8_t const publicKey[32], void const * message, size_t length, uint8_t signature[64]);

bool ed25519Verify(uint8_t const publicKey[32], void const * message, size_t length, uint8_t const signature[64]);


} // end of namespace
