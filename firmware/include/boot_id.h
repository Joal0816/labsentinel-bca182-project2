#ifndef LABSENTINEL_BOOT_ID_H
#define LABSENTINEL_BOOT_ID_H

/* Format "<device_id>-<8 hex digits>" from a per-boot entropy word. */
void boot_id_init(const char *device_id);
const char *boot_id_get(void);

#endif
