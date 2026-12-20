#include "utils.h"


int find_cmdslot(HBA_PORT *port) {
	uint32_t slots = (port->sact | port->ci);
	for (int i = 0; i < 32; i++) {
		if ((slots & 1) == 0) return i;
		slots >>= 1;
	}
	return -1;
}
