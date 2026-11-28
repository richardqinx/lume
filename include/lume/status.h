/*
 * Lume Kernel
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Richard Qin
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef LUME_STATUS_H
#define LUME_STATUS_H

#include <linux/types.h>

typedef s32 lx_status_t;

// Operation succeeded.
#define LX_OK ((lx_status_t)0)

// The system encountered an unspecified internal error.
#define LX_ERR_INTERNAL ((lx_status_t)-1)

// The operation is not supported.
#define LX_ERR_NOT_SUPPORTED ((lx_status_t)-2)

// A required system resource is unavailable.
#define LX_ERR_NO_RESOURCES ((lx_status_t)-3)

// Required memory could not be allocated.
#define LX_ERR_NO_MEMORY ((lx_status_t)-4)

// The operation was interrupted and should be retried.
#define LX_ERR_INTERNAL_INTR_RETRY ((lx_status_t)-6)

// An argument is invalid.
#define LX_ERR_INVALID_ARGS ((lx_status_t)-10)

// A specified handle is invalid.
#define LX_ERR_BAD_HANDLE ((lx_status_t)-11)

// The object has the wrong type.
#define LX_ERR_WRONG_TYPE ((lx_status_t)-12)

// The system call number is invalid.
#define LX_ERR_BAD_SYSCALL ((lx_status_t)-13)

// An argument is outside the valid range.
#define LX_ERR_OUT_OF_RANGE ((lx_status_t)-14)

// The caller-provided buffer is too small.
#define LX_ERR_BUFFER_TOO_SMALL ((lx_status_t)-15)

// The current state does not permit the operation.
#define LX_ERR_BAD_STATE ((lx_status_t)-20)

// The operation timed out.
#define LX_ERR_TIMED_OUT ((lx_status_t)-21)

// The operation cannot proceed until a prerequisite is met.
#define LX_ERR_SHOULD_WAIT ((lx_status_t)-22)

// The operation was canceled.
#define LX_ERR_CANCELED ((lx_status_t)-23)

// The remote peer is closed.
#define LX_ERR_PEER_CLOSED ((lx_status_t)-24)

// The requested entity was not found.
#define LX_ERR_NOT_FOUND ((lx_status_t)-25)

// The requested entity already exists.
#define LX_ERR_ALREADY_EXISTS ((lx_status_t)-26)

// The entity is already owned or controlled.
#define LX_ERR_ALREADY_BOUND ((lx_status_t)-27)

// The subject is temporarily unavailable.
#define LX_ERR_UNAVAILABLE ((lx_status_t)-28)

// The caller lacks permission for the operation.
#define LX_ERR_ACCESS_DENIED ((lx_status_t)-30)

// An unspecified I/O error occurred.
#define LX_ERR_IO ((lx_status_t)-40)

// The device rejected the I/O operation.
#define LX_ERR_IO_REFUSED ((lx_status_t)-41)

// The I/O data failed an integrity check.
#define LX_ERR_IO_DATA_INTEGRITY ((lx_status_t)-42)

// The I/O data is unavailable or lost.
#define LX_ERR_IO_DATA_LOSS ((lx_status_t)-43)

// The device is no longer present.
#define LX_ERR_IO_NOT_PRESENT ((lx_status_t)-44)

// The device produced more data than expected.
#define LX_ERR_IO_OVERRUN ((lx_status_t)-45)

// The I/O operation missed its deadline.
#define LX_ERR_IO_MISSED_DEADLINE ((lx_status_t)-46)

// The I/O data or parameter is invalid.
#define LX_ERR_IO_INVALID ((lx_status_t)-47)

// The path is invalid or too long.
#define LX_ERR_BAD_PATH ((lx_status_t)-50)

// The object is not a directory.
#define LX_ERR_NOT_DIR ((lx_status_t)-51)

// The object is not a regular file.
#define LX_ERR_NOT_FILE ((lx_status_t)-52)

// The operation exceeds a filesystem size limit.
#define LX_ERR_FILE_BIG ((lx_status_t)-53)

// The filesystem or device has no space.
#define LX_ERR_NO_SPACE ((lx_status_t)-54)

// The directory is not empty.
#define LX_ERR_NOT_EMPTY ((lx_status_t)-55)

// Stop processing further items.
#define LX_ERR_STOP ((lx_status_t)-60)

// Advance to the next item.
#define LX_ERR_NEXT ((lx_status_t)-61)

// Asynchronous work owns continuation of the operation.
#define LX_ERR_ASYNC ((lx_status_t)-62)

// The protocol is not supported.
#define LX_ERR_PROTOCOL_NOT_SUPPORTED ((lx_status_t)-70)

// The destination address is unreachable.
#define LX_ERR_ADDRESS_UNREACHABLE ((lx_status_t)-71)

// The address is already in use.
#define LX_ERR_ADDRESS_IN_USE ((lx_status_t)-72)

// The socket is not connected.
#define LX_ERR_NOT_CONNECTED ((lx_status_t)-73)

// The peer refused the connection.
#define LX_ERR_CONNECTION_REFUSED ((lx_status_t)-74)

// The connection was reset.
#define LX_ERR_CONNECTION_RESET ((lx_status_t)-75)

// The connection was aborted.
#define LX_ERR_CONNECTION_ABORTED ((lx_status_t)-76)

// A task was killed during an operation.
#define LX_ERR_INTERNAL_INTR_KILLED ((lx_status_t)-502)

#ifdef __cplusplus
[[nodiscard]] constexpr const char *
#else
static inline const char *
#endif
lx_status_string (lx_status_t status)
{
  switch (status)
    {
    case LX_OK:
      return "LX_OK";
    case LX_ERR_INTERNAL:
      return "LX_ERR_INTERNAL";
    case LX_ERR_NOT_SUPPORTED:
      return "LX_ERR_NOT_SUPPORTED";
    case LX_ERR_NO_RESOURCES:
      return "LX_ERR_NO_RESOURCES";
    case LX_ERR_NO_MEMORY:
      return "LX_ERR_NO_MEMORY";
    case LX_ERR_INTERNAL_INTR_RETRY:
      return "LX_ERR_INTERNAL_INTR_RETRY";
    case LX_ERR_INVALID_ARGS:
      return "LX_ERR_INVALID_ARGS";
    case LX_ERR_BAD_HANDLE:
      return "LX_ERR_BAD_HANDLE";
    case LX_ERR_WRONG_TYPE:
      return "LX_ERR_WRONG_TYPE";
    case LX_ERR_BAD_SYSCALL:
      return "LX_ERR_BAD_SYSCALL";
    case LX_ERR_OUT_OF_RANGE:
      return "LX_ERR_OUT_OF_RANGE";
    case LX_ERR_BUFFER_TOO_SMALL:
      return "LX_ERR_BUFFER_TOO_SMALL";
    case LX_ERR_BAD_STATE:
      return "LX_ERR_BAD_STATE";
    case LX_ERR_TIMED_OUT:
      return "LX_ERR_TIMED_OUT";
    case LX_ERR_SHOULD_WAIT:
      return "LX_ERR_SHOULD_WAIT";
    case LX_ERR_CANCELED:
      return "LX_ERR_CANCELED";
    case LX_ERR_PEER_CLOSED:
      return "LX_ERR_PEER_CLOSED";
    case LX_ERR_NOT_FOUND:
      return "LX_ERR_NOT_FOUND";
    case LX_ERR_ALREADY_EXISTS:
      return "LX_ERR_ALREADY_EXISTS";
    case LX_ERR_ALREADY_BOUND:
      return "LX_ERR_ALREADY_BOUND";
    case LX_ERR_UNAVAILABLE:
      return "LX_ERR_UNAVAILABLE";
    case LX_ERR_ACCESS_DENIED:
      return "LX_ERR_ACCESS_DENIED";
    case LX_ERR_IO:
      return "LX_ERR_IO";
    case LX_ERR_IO_REFUSED:
      return "LX_ERR_IO_REFUSED";
    case LX_ERR_IO_DATA_INTEGRITY:
      return "LX_ERR_IO_DATA_INTEGRITY";
    case LX_ERR_IO_DATA_LOSS:
      return "LX_ERR_IO_DATA_LOSS";
    case LX_ERR_IO_NOT_PRESENT:
      return "LX_ERR_IO_NOT_PRESENT";
    case LX_ERR_IO_OVERRUN:
      return "LX_ERR_IO_OVERRUN";
    case LX_ERR_IO_MISSED_DEADLINE:
      return "LX_ERR_IO_MISSED_DEADLINE";
    case LX_ERR_IO_INVALID:
      return "LX_ERR_IO_INVALID";
    case LX_ERR_BAD_PATH:
      return "LX_ERR_BAD_PATH";
    case LX_ERR_NOT_DIR:
      return "LX_ERR_NOT_DIR";
    case LX_ERR_NOT_FILE:
      return "LX_ERR_NOT_FILE";
    case LX_ERR_FILE_BIG:
      return "LX_ERR_FILE_BIG";
    case LX_ERR_NO_SPACE:
      return "LX_ERR_NO_SPACE";
    case LX_ERR_NOT_EMPTY:
      return "LX_ERR_NOT_EMPTY";
    case LX_ERR_STOP:
      return "LX_ERR_STOP";
    case LX_ERR_NEXT:
      return "LX_ERR_NEXT";
    case LX_ERR_ASYNC:
      return "LX_ERR_ASYNC";
    case LX_ERR_PROTOCOL_NOT_SUPPORTED:
      return "LX_ERR_PROTOCOL_NOT_SUPPORTED";
    case LX_ERR_ADDRESS_UNREACHABLE:
      return "LX_ERR_ADDRESS_UNREACHABLE";
    case LX_ERR_ADDRESS_IN_USE:
      return "LX_ERR_ADDRESS_IN_USE";
    case LX_ERR_NOT_CONNECTED:
      return "LX_ERR_NOT_CONNECTED";
    case LX_ERR_CONNECTION_REFUSED:
      return "LX_ERR_CONNECTION_REFUSED";
    case LX_ERR_CONNECTION_RESET:
      return "LX_ERR_CONNECTION_RESET";
    case LX_ERR_CONNECTION_ABORTED:
      return "LX_ERR_CONNECTION_ABORTED";
    case LX_ERR_INTERNAL_INTR_KILLED:
      return "LX_ERR_INTERNAL_INTR_KILLED";
    default:
      return "LX_ERR_UNKNOWN";
    }
}

#endif // LUME_STATUS_H
