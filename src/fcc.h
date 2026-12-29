// SPDX-License-Identifier: AGPL-3.0-or-later
/* fcc.c: the setting "fcc", FCC mode on or off. Hooks in the stock UI, part of the preload. */
#ifndef QOL_FCC_H
#define QOL_FCC_H
#include "tg.h"

void fcc_init(const tg_host *host);     /* before the first call of the hooks: until then they pass through */
#endif
