// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Zentrale Auswahl der Firmware-Sprache (Kconfig LBA_LANGUAGE, siehe docs/LANGUAGE.md).
// Alle Laufzeittexte (Konsole, Log, Fehlermeldungen) stehen als LBA_T_<NAME> in lba_text_<code>.h.
#include "sdkconfig.h"

#if defined(CONFIG_LBA_LANGUAGE_DE)
#include "lba_text_de.h"
#elif defined(CONFIG_LBA_LANGUAGE_EN)
#include "lba_text_en.h"
#else
#error "Keine Firmware-Sprache gewählt: Kconfig LBA_LANGUAGE (siehe docs/LANGUAGE.md)"
#endif
