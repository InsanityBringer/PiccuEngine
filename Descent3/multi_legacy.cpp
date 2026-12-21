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

#include <math.h>
#include <stdint.h>

#include "multi.h"
#include "multi_legacy.h"
#include "game.h"
#include "Mission.h"
#include "room.h"
#include "ship.h"
#include "stringtable.h"

// The level checksum as 1.4 computes it
static int Legacy_level_checksum = 0;

// Client only. The level checksum of the legacy server we're on
static int Legacy_server_checksum = 0;

// Server only. What we know about the client in each slot
struct legacy_client_info
{
	unsigned int net_id;	// What it greets us with if it speaks the legacy version, 0 if it wasn't offered that
	int version;			// The version it speaks, 0 if we don't know yet
	int asks;				// How often it asked for the level before we knew
};
static legacy_client_info Legacy_clients[MAX_NET_PLAYERS];

// A client asks for the level right away, and then every 5 seconds for a minute
#define MAX_ASKS_WITHOUT_GREETING	3

bool MultiCanJoinVersion(int version)
{
#if !defined(DEMO) && !defined(OEM)		// These have protocol versions of their own
	if (version == MULTI_VERSION_LEGACY)
		return true;
#endif

	return version == MULTI_VERSION;
}

bool MultiServerAcceptsVersion(int version)
{
	if (version == MULTI_VERSION_LEGACY && (Netgame.flags & NF_NO_LEGACY_CLIENTS))
		return false;

	return MultiCanJoinVersion(version);
}

void MultiClientConnected(int slot, unsigned int legacy_net_id)
{
	ASSERT(slot >= 0 && slot < MAX_NET_PLAYERS);

	Legacy_clients[slot].net_id = legacy_net_id;
	Legacy_clients[slot].version = legacy_net_id == 0 ? MULTI_VERSION : 0;
	Legacy_clients[slot].asks = 0;
}

bool MultiClientGreeted(int slot, unsigned int net_id)
{
	ASSERT(slot >= 0 && slot < MAX_NET_PLAYERS);

	legacy_client_info* client = &Legacy_clients[slot];
	int version;

	if (net_id == NetPlayers[slot].secret_net_id)
		version = MULTI_VERSION;
	else if (client->net_id != 0 && net_id == client->net_id)
		version = MULTI_VERSION_LEGACY;
	else
		return false;

	if (client->version == 0)
		client->version = version;

	return client->version == version;
}

bool MultiClientVersionKnown(int slot)
{
	ASSERT(slot >= 0 && slot < MAX_NET_PLAYERS);

	return Legacy_clients[slot].version != 0;
}

bool MultiClientGreetingLost(int slot)
{
	ASSERT(slot >= 0 && slot < MAX_NET_PLAYERS);

	if (++Legacy_clients[slot].asks < MAX_ASKS_WITHOUT_GREETING)
		return false;

	Legacy_clients[slot].version = MULTI_VERSION;
	return true;
}

bool MultiClientIsLegacy(int slot)
{
	ASSERT(slot >= 0 && slot < MAX_NET_PLAYERS);

	return Legacy_clients[slot].version == MULTI_VERSION_LEGACY;
}

bool MultiServerIsLegacy()
{
	return Netgame.server_version == MULTI_VERSION_LEGACY;
}

// Converts the way 1.4 did, by dropping the fraction and keeping the low 32 bits
static int LegacyToInt(double val)
{
	return (int)(int64_t)val;
}

// Adds with wraparound
static int LegacyAdd(int a, int b)
{
	return (int)((unsigned int)a + (unsigned int)b);
}

// Returns 1.4's checksum for this ship
static int LegacyShipChecksum(int ship_index)
{
	const ship* s = &Ships[ship_index];
	int num;

	num = LegacyToInt(s->phys_info.full_thrust * 10.0);
	num = LegacyToInt(num + s->phys_info.full_rotthrust * 10.0);
	num = LegacyToInt(num + s->phys_info.mass * 100.0);
	num = LegacyToInt(num + s->phys_info.drag * 100.0);
	num = LegacyToInt(num + s->phys_info.rotdrag * 100.0);

	// 1.4 only looks at the first weapon battery
	for (int i = 0; i < MAX_WB_FIRING_MASKS; i++)
		num = LegacyToInt(num + s->static_wb[0].gp_fire_wait[i] * 100.0);

	return num;
}

int MultiLegacyGetChecksum(int ship_index)
{
	return LegacyAdd(Legacy_level_checksum, LegacyShipChecksum(ship_index));
}

void MultiLegacySetServerChecksum(int checksum, int ship_index)
{
	Legacy_server_checksum = (int)((unsigned int)checksum - (unsigned int)LegacyShipChecksum(ship_index));
}

bool MultiLegacyCheckLevel()
{
	if (!(Game_mode & GM_MULTI) || Netgame.local_role != LR_CLIENT || !MultiServerIsLegacy())
		return true;

	if (Legacy_server_checksum == Legacy_level_checksum)
		return true;

	mprintf((0, "Level checksum is %d, but the server has %d!\n", Legacy_level_checksum, Legacy_server_checksum));
	ShowProgressScreen(TXT_MLTLEVELNOMATCH, "Remove any ship modifications if you have any loaded");
	Sleep(2000);
	return false;
}

void LegacyChecksumRestart()
{
	Legacy_level_checksum = 0;
}

void LegacyChecksumAddCoord(float val)
{
	Legacy_level_checksum = LegacyAdd(Legacy_level_checksum, LegacyToInt(val) >> 4);
}

void LegacyChecksumAddPosition(const vector* pos)
{
	LegacyChecksumAddCoord(pos->x);
	LegacyChecksumAddCoord(pos->y);
	LegacyChecksumAddCoord(pos->z);
}

void LegacyChecksumAddHeight(ubyte height)
{
	Legacy_level_checksum = LegacyAdd(Legacy_level_checksum, height);
}

// 1.4 adds up the whole part of each face's normal, so only faces that point exactly along an axis count, and
// being off by the last bit makes a different checksum. This is therefore ComputeNormal() with the precision
// that 1.4 has: vectors are stored as floats, and everything in between is a double.
void LegacyChecksumAddFace(const room* rp, int facenum)
{
	const face* fp = &rp->faces[facenum];
	float normal[3] = { 0.0f, 0.0f, 0.0f };
	float largest_mag = 0.0f;

	for (int i = 0; i < fp->num_verts; i++)
	{
		const vector* v0 = &rp->verts[fp->face_verts[i]];
		const vector* v1 = &rp->verts[fp->face_verts[(i + 1) % fp->num_verts]];
		const vector* v2 = &rp->verts[fp->face_verts[(i + 2) % fp->num_verts]];

		float ax = (float)((double)v1->x - v0->x);
		float ay = (float)((double)v1->y - v0->y);
		float az = (float)((double)v1->z - v0->z);
		float bx = (float)((double)v2->x - v1->x);
		float by = (float)((double)v2->y - v1->y);
		float bz = (float)((double)v2->z - v1->z);

		float nx = (float)((double)ay * bz - (double)az * by);
		float ny = (float)((double)az * bx - (double)ax * bz);
		float nz = (float)((double)ax * by - (double)ay * bx);

		double mag = sqrt((double)nx * nx + (double)ny * ny + (double)nz * nz);
		if (mag > largest_mag)
		{
			normal[0] = (float)(nx / mag);
			normal[1] = (float)(ny / mag);
			normal[2] = (float)(nz / mag);
			largest_mag = (float)mag;
		}
	}

	for (int i = 0; i < 3; i++)
		Legacy_level_checksum = LegacyAdd(Legacy_level_checksum, LegacyToInt(normal[i]));
}
