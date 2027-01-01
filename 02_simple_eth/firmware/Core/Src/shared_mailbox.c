#include "shared_mailbox.h"
__attribute__((section(".shared_sram4"), aligned(32), used))
CapstoneSharedMailbox g_capstone_mailbox;
