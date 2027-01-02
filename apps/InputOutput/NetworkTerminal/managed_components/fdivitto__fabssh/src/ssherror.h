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
 * @brief This file contains the error codes: fabssh::Error.
 */


namespace fabssh {


/** @brief Reason of a failure, see Session::error() */
enum class Error {
  None,               /**< No error */
  Resolve,            /**< Host name not found */
  Connect,            /**< The TCP connection failed */
  Timeout,            /**< The server doesn't answer */
  Closed,             /**< Connection closed by the server */
  Protocol,           /**< Unexpected or malformed data from the server */
  Algorithms,         /**< No algorithm in common with the server */
  HostKeyInvalid,     /**< The server failed to prove that it owns its host key */
  HostKeyRejected,    /**< Host key unknown or changed, and not accepted */
  AuthFailed,         /**< Wrong user, password or key, or authentication method not allowed */
  Channel,            /**< The server refused a channel or a request */
  Memory,             /**< Not enough memory */
  Crypto,             /**< Unexpected failure of a cryptographic function */
  State,              /**< Not possible in the current state (for example: not connected) */
};


} // end of namespace
