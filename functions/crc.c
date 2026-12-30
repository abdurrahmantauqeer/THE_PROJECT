#include "../header/headers.h"

// Standard IEEE 802.3 CRC32 algorithm (polynomial 0xEDB88320)
uint32_t compute_crc32(const uint8_t *data, size_t length) {
  uint32_t crc = 0xFFFFFFFF;

  for (size_t i = 0; i < length; i++) {
    crc ^= data[i]; // Mix the next byte into the CRC

    // Process all 8 bits of this byte
    for (int bit = 0; bit < 8; bit++) {
      if (crc & 1) {
        crc = (crc >> 1) ^ 0xEDB88320;
      } else {
        crc = crc >> 1;
      }
    }
  }

  return ~crc; // Flip all bits at the end (standard CRC32 convention)
}
