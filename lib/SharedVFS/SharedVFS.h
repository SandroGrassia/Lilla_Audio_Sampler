/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include "config.h"


// VFS/Virtual File System

static constexpr int PACKETS = 1024;
static constexpr int PACKET_DIM = 65536;  // number of bytes in a packet = 256 blocks of 128 samples (256 bytes)
static constexpr int PACKET_BLOCKS = 256; // number of AUDIO_BLOCKs in a packet
static constexpr int PACKETS_LAG = 3;     // Live Sampler: number of packets always EMPTY between last packet recorderd and first packet recorded
static constexpr int FLASH_FREE_SPACE = 131072;  // 512 AUDIO_BLOCKs - minimum space free in Flash chip
static constexpr int VFS_PACKETS_MIN = 20;       // 20x256x2.9ms = 14.8s
static constexpr int VFS_PACKETS_MAX = 512;      // maximum number of Packet in Flash chip <= PACKETS
static constexpr int VFS_PACKETS_DS = 512;       // <= VFS_PACKETS_MAX / 2 ; maximum number of Packets for Direct Sampler
static constexpr int RECORDINGS = 30; // number of recordings allowed; a single recording is made up with a group of 64KB "packets" stored in Flash chip
extern int VFS_FAT_table[VFS_PACKETS_DS]; // contiene il Recording_id cui appartiene il packet
extern int VFS_packets; // number of Packets on FLASH (maximum is VFS_PACKETS_MAX)
extern int VFS_packets_max;
extern int DS_First_packet; // First packet in the Direct Sampling Flash area.
extern int DS_VFS_packets; // Exclusive upper bound of the Direct Sampling packet area.

int VFS_Get_packets_free(void); // Count available packets in the Direct Sampling area.

// Packet filenames used by Direct Sampling.
static constexpr char RECORDING_PACKET_PREFIX[] = "LillaR";
static constexpr int NAME_PACKET_SIZE = sizeof(RECORDING_PACKET_PREFIX) - 1 + 5 + sizeof(".raw"); // Prefix, uint16_t decimal ID, extension and terminator.

// Requires a valid packet ID; the returned pointer belongs to the caller buffer.
const char *Get_packet_name(uint16_t packet_id, char (&name)[NAME_PACKET_SIZE]);

struct VFS_Recording // runtime
{
    int first_packet; // if stereo is Left channel's first packet (Right channel's first packet is .first_packet + 1)
    int packets;      // packets per channel

    // Byte count per channel; derived in RAM, not stored in FRAM.
    uint32_t bytes;
    float seconds;
    bool stereo;
    bool consistent;
};
extern VFS_Recording Recording[RECORDINGS];
