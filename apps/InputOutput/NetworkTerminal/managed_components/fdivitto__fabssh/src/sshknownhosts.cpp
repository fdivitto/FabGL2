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

#include "nvs.h"

#include "fabssh.h"
#include "sshbuffer.h"
#include "sshcrypto.h"


namespace fabssh {


// Record: host name, port, key. The NVS key (max 15 characters) is a hash of host name and port.


static std::string recordKey(char const * host, int port)
{
  SHA256 sha;
  uint8_t hash[32] = { 0 };
  char portStr[12];
  snprintf(portStr, sizeof(portStr), ":%d", port);
  sha.update(host, strlen(host));
  sha.update(portStr, strlen(portStr));
  if (!sha.finish(hash))
    return "";
  char key[15];
  for (int i = 0; i < 7; ++i)
    snprintf(key + i * 2, 3, "%02x", hash[i]);
  return key;
}


bool NVSKnownHosts::get(char const * host, int port, HostKey & key)
{
  nvs_handle_t nvs;
  if (nvs_open(m_namespace, NVS_READONLY, &nvs) != ESP_OK)
    return false;
  auto name = recordKey(host, port);
  size_t size = 0;
  Buffer record;
  bool ok = nvs_get_blob(nvs, name.c_str(), nullptr, &size) == ESP_OK && size > 0 && record.resize(size) &&
            nvs_get_blob(nvs, name.c_str(), record.data(), &size) == ESP_OK;
  nvs_close(nvs);
  if (!ok)
    return false;

  Reader r(record.data(), size);
  auto savedHost = r.getString();
  auto savedPort = r.getU32();
  auto blob      = r.getString();
  if (!r.ok() || !savedHost.equals(host) || savedPort != (uint32_t) port || publicKeyType(blob) == KeyType::None)
    return false;
  key.type = publicKeyType(blob);
  key.blob.assign(blob.data, blob.data + blob.size);
  return true;
}


bool NVSKnownHosts::set(char const * host, int port, HostKey const & key)
{
  Buffer record;
  record.putString(host);
  record.putU32(port);
  record.putString(key.blob.data(), key.blob.size());
  nvs_handle_t nvs;
  if (!record.ok() || nvs_open(m_namespace, NVS_READWRITE, &nvs) != ESP_OK)
    return false;
  bool ok = nvs_set_blob(nvs, recordKey(host, port).c_str(), record.data(), record.size()) == ESP_OK && nvs_commit(nvs) == ESP_OK;
  nvs_close(nvs);
  return ok;
}


bool NVSKnownHosts::remove(char const * host, int port)
{
  nvs_handle_t nvs;
  if (nvs_open(m_namespace, NVS_READWRITE, &nvs) != ESP_OK)
    return false;
  bool ok = nvs_erase_key(nvs, recordKey(host, port).c_str()) == ESP_OK && nvs_commit(nvs) == ESP_OK;
  nvs_close(nvs);
  return ok;
}


} // end of namespace
