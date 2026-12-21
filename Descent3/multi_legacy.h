/*
* Descent 3: Piccu Engine
*
* This program is free software: you can redistribute it and/or modify
* it under the terms of the GNU General Public License as published by
* the Free Software Foundation, either version 3 of the License, or
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
* GNU General Public License for more details.
*
* You should have received a copy of the GNU General Public License
* along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#ifndef MULTI_LEGACY_H
#define MULTI_LEGACY_H

#include "pstypes.h"
#include "vecmat_external.h"

struct room;

// Multiplayer with the retail 1.4 release.
//
// 1.4 speaks version 9 of the protocol and 1.5 speaks version 10. They only differ in how a client is
// checked to have the same level and ships as the server:
//
// Version 9:	The server adds a checksum to MP_LEVEL_INFO, and the client compares it with its own.
// Version 10:	The server adds a salt to MP_DONE_OBJECTS, the client answers with a MD5 digest in
//				MP_REQUEST_WORLD_STATES, and the server compares it with its own. A client that doesn't
//				match is sent MP_REJECTED_CHECKSUM, which 1.4 doesn't know about.
#define MULTI_VERSION_LEGACY	9

// Client only. Returns true if we can join a server that uses this version of the protocol
bool MultiCanJoinVersion(int version);

// Server only. Returns true if clients that use this version of the protocol can join us
// The host decides about the legacy one, with NF_NO_LEGACY_CLIENTS. 1.4 checks its own level and ships, so
// a host who wants every player to pass the version 10 check has to keep it out.
bool MultiServerAcceptsVersion(int version);

// A client gets a different id for each version that the server offers it, and greets the server with the one
// for the version it speaks. The greeting is unreliable and only sent once by older releases, so it can get
// lost. Until it's there we don't know what the client speaks, and can't send it a MP_LEVEL_INFO.

// Server only. Called when a client has been given a slot. legacy_net_id is the id for the legacy version,
// or 0 if the client wasn't offered it.
void MultiClientConnected(int slot, unsigned int legacy_net_id);

// Server only. Returns true if this greeting is from the client in this slot
// The first one settles which version the client speaks.
bool MultiClientGreeted(int slot, unsigned int net_id);

// Server only. Returns true if we know which version the client in this slot speaks: it greeted us, or it was
// only offered one
bool MultiClientVersionKnown(int slot);

// Server only. Called when a client asks for the level before we know its version. It asks again every few seconds.
// Returns true when it has asked so often that the greeting won't come anymore. The client then counts as one of
// the current version from there on, as the answer it gets makes a legacy one leave.
bool MultiClientGreetingLost(int slot);

// Server only. Returns true if the client in this slot speaks the legacy protocol
bool MultiClientIsLegacy(int slot);

// Client only. Returns true if the server we're on speaks the legacy protocol
bool MultiServerIsLegacy();

// Client only. Keeps the checksum that a legacy server sent in MP_LEVEL_INFO
void MultiLegacySetServerChecksum(int checksum, int ship_index);

// Checks the level that was just loaded against what the legacy server sent, if we're on one
// Returns false, after telling the player, if they don't match and we can't play here
bool MultiLegacyCheckLevel();

// The checksum to send a legacy client that is flying this ship
int MultiLegacyGetChecksum(int ship_index);

// These build 1.4's level checksum while a level is loading
void LegacyChecksumRestart();
void LegacyChecksumAddCoord(float val);
void LegacyChecksumAddPosition(const vector* pos);
void LegacyChecksumAddHeight(ubyte height);
void LegacyChecksumAddFace(const room* rp, int facenum);

#endif
