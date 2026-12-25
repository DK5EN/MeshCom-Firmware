#include "rm_list.h"

#include <mc5_rm.h>

const char *rmListName(uint8_t no) { return mc5RmName(no); }
size_t rmListCount() { return RM_COMMAND_COUNT; }
bool rmListIsSync(uint8_t no) { return mc5RmIsSync(no); }
