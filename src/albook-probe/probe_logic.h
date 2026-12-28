/* probe_logic.h -- the parts of AlBook Probe, a program that reads a PowerBook's hardware, that need neither the Toolbox
 * nor the hardware. The probe and its host test (neither is published) both include this file, so the test runs this
 * very text.
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 *   1. KeyWest I2C transfers: ../keywest/keywest_i2c.h, in a file of its own since 2026-12-28 (ported from Linux).
 *   2. MII, for the network chips: the fields of each PHY register (IEEE 802.3 clauses 22 and 40; Broadcom and Marvell
 *      vendor registers as Linux's include/linux/sungem_phy.h names them), which chip an ID names (as in the table of
 *      Linux's drivers/net/sungem_phy.c, (c) 2002-2007 Benjamin Herrenschmidt), the class the Mac OS ROM's Ethernet
 *      driver files it in (gmac_lanLib.pef, md5 e401835d, code+0x11A0), and the MAC set-up that class leads to
 *      (code+0x24F0). All read 2026-12-17. Keyboard Backlight Extension carries this part and does not use it.
 *
 * What the includer defines first: see keywest_i2c.h.
 */

#ifndef PROBE_LOGIC_H
#define PROBE_LOGIC_H

#include "../keywest/keywest_i2c.h"     /* 1. KeyWest, and Flags() */

/* ==== 2. MII ================================================================================================ */

#define NPHYREG 32
typedef struct {
    int     addr;                  /* MII address, 0-31                                                       */
    Boolean have[NPHYREG];         /* read without a timeout or a fault                                       */
    UInt16  v[NPHYREG];
    Boolean haveBmsr1;
    UInt16  bmsr1;                 /* BMSR's first read: its link bit latches low until it is read            */
} Phy;

static UInt32 PhyId(const Phy *p) { return ((UInt32)p->v[2] << 16) | p->v[3]; }

/* Linux's sungem_phy.c table (v6.12), with the masks it uses, and the LXT971 the ROM knows. */
typedef struct { UInt32 id, mask; const char *name; Boolean gig; } PhyName;
static const PhyName kPhyNames[] = {
    { 0x00406210UL, 0xFFFFFFF0UL, "Broadcom BCM5201", false },
    { 0x004061E0UL, 0xFFFFFFF0UL, "Broadcom BCM5221", false },
    { 0x0143BC30UL, 0xFFFFFFF0UL, "Broadcom BCM5241", false },
    { 0x00206040UL, 0xFFFFFFF0UL, "Broadcom BCM5400", true },
    { 0x00206050UL, 0xFFFFFFF0UL, "Broadcom BCM5401", true },
    { 0x00206070UL, 0xFFFFFFF0UL, "Broadcom BCM5411", true },
    { 0x002060E0UL, 0xFFFFFFF0UL, "Broadcom BCM5421", true },
    { 0x002062E0UL, 0xFFFFFFF0UL, "Broadcom BCM5421-K2", true },
    { 0x002060C0UL, 0xFFFFFFF0UL, "Broadcom BCM5461", true },
    { 0x002060D0UL, 0xFFFFFFF0UL, "Broadcom BCM5462-Vesta", true },
    { 0x01410C20UL, 0xFFFFFFF0UL, "Marvell 88E1101 v1", true },
    { 0x01410C60UL, 0xFFFFFFF0UL, "Marvell 88E1101 v2", true },
    { 0x01410CC0UL, 0xFFFFFFF0UL, "Marvell 88E1111", true },
    { 0x001378E0UL, 0xFFFFFFF0UL, "Level One / Intel LXT971", false },
};

static const PhyName *PhyLookup(UInt32 id)
{
    unsigned i;
    for (i = 0; i < sizeof(kPhyNames) / sizeof(kPhyNames[0]); i++)
        if ((id & kPhyNames[i].mask) == kPhyNames[i].id) return &kPhyNames[i];
    return NULL;
}

/* The families this probe reads vendor registers of, by ID 1 (the OUI's upper bits). */
enum { FAM_OTHER, FAM_BCM_GIG, FAM_BCM_FE, FAM_MARVELL, FAM_LXT };
static int PhyFamily(UInt16 id1)
{
    switch (id1) {
    case 0x0020: return FAM_BCM_GIG;      /* BCM54xx                                                          */
    case 0x0040: return FAM_BCM_FE;       /* BCM5201, BCM5221                                                 */
    case 0x0143: return FAM_BCM_FE;       /* BCM5241                                                          */
    case 0x0141: return FAM_MARVELL;
    case 0x0013: return FAM_LXT;
    default:     return FAM_OTHER;
    }
}
static const char *FamilyName(int f)
{
    switch (f) {
    case FAM_BCM_GIG: return "Broadcom gigabit (BCM54xx)";
    case FAM_BCM_FE:  return "Broadcom 10/100";
    case FAM_MARVELL: return "Marvell";
    case FAM_LXT:     return "Level One / Intel";
    default:          return "another vendor";
    }
}

/* What the probe reads: the IEEE registers of every PHY, plus each family's vendor registers that do not
 * change when read. Never read: Broadcom 0x1A (interrupt status, clears on read; the driver's MIF poll reads
 * it), 0x12-0x14 (error counters, clear on read), 0x15 (DSP/expansion data), 0x17, 0x1F; Marvell 0x13
 * (interrupt status) and 0x15 (error counter); LXT 0x13 (interrupt status). */
static const UInt8 kStdRegs[]    = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0F };
static const UInt8 kBcmGigRegs[] = { 0x10, 0x11, 0x18, 0x19, 0x1B, 0x1C, 0x1D, 0x1E };
static const UInt8 kBcmFeRegs[]  = { 0x10, 0x11, 0x18, 0x19, 0x1B };
static const UInt8 kMrvlRegs[]   = { 0x10, 0x11, 0x12, 0x14, 0x16, 0x1B };
static const UInt8 kLxtRegs[]    = { 0x10, 0x11, 0x12 };

static const UInt8 *FamilyRegs(int fam, int *n)
{
    switch (fam) {
    case FAM_BCM_GIG: *n = (int)sizeof(kBcmGigRegs); return kBcmGigRegs;
    case FAM_BCM_FE:  *n = (int)sizeof(kBcmFeRegs);  return kBcmFeRegs;
    case FAM_MARVELL: *n = (int)sizeof(kMrvlRegs);   return kMrvlRegs;
    case FAM_LXT:     *n = (int)sizeof(kLxtRegs);    return kLxtRegs;
    default:          *n = 0;                        return NULL;
    }
}

/* ---- the ROM's Ethernet driver (gmac_lanLib.pef md5 e401835d), read 2026-12-17 ----
 * code+0x11A0 reads MII register 3 of address 0, drops the revision nibble, and files the PHY in a class
 * (flags at gGMAC+0). Nothing else is compared: ID 1 is never read there. */
typedef struct { UInt16 id2; UInt16 flags; const char *name; } RomClass;
static const RomClass kRomClasses[] = {
    { 0x6050, 0x060, "BCM5401" },
    { 0x0C50, 0x400, "Marvell 88E1101" }, { 0x0C20, 0x400, "Marvell 88E1101" },
    { 0x0C40, 0x400, "Marvell 88E1101" }, { 0x0C60, 0x400, "Marvell 88E1101" },
    { 0x6040, 0x020, "BCM5400" },
    { 0x61E0, 0x010, "BCM5221" },
    { 0x6070, 0x0A0, "BCM5411" },
    { 0x60E0, 0x120, "BCM5421" },
    { 0x78E0, 0x200, "LXT971" },
};

static const RomClass *RomClassOf(UInt16 id2)
{
    unsigned i;
    for (i = 0; i < sizeof(kRomClasses) / sizeof(kRomClasses[0]); i++)
        if ((id2 & 0xFFF0) == kRomClasses[i].id2) return &kRomClasses[i];
    return NULL;
}

/* The MAC set-up the ROM's link routine (code+0x24F0) picks once the link is up, for the classes whose
 * register it was read for: Broadcom gigabit (flags & 0x20) reads aux status 0x19 bits 10-8; no class, or the
 * BCM5221 (0x10), reads register 0x18 bits 1-0 as the BCM5221's speed (bit 1) and duplex (bit 0). The Marvell
 * (0x400) and LXT (0x200) paths read 0x11, whose decode in that code was not read: not modelled.
 * xif = XIF config 0x603C, tx = TX MAC config 0x6030 bits 1-2 (ICS|ICOLL = full duplex) and 9 (carrier ext). */
typedef struct { Boolean modelled; Boolean known; UInt32 xif, tx; int speed, fd; const char *why; } RomPred;

static RomPred RomPredict(const RomClass *c, const Phy *p)
{
    RomPred r;
    UInt16  flags = c ? c->flags : 0;
    memset(&r, 0, sizeof(r));
    if (flags & 0x20) {
        r.modelled = true;
        if (!p->have[0x19]) { r.why = "aux status 0x19 not read"; return r; }
        r.known = true;
        switch (p->v[0x19] & 0x700) {
        case 0x700: r.xif = 0x9; r.tx = 0x006; r.speed = 1000; r.fd = 1; r.why = "0x19 bits 10-8 = 7: 1000 full"; break;
        case 0x600: r.xif = 0xD; r.tx = 0x200; r.speed = 1000; r.fd = 0; r.why = "0x19 bits 10-8 = 6: 1000 half"; break;
        case 0x500: r.xif = 0x1; r.tx = 0x006; r.speed = 100;  r.fd = 1; r.why = "0x19 bits 10-8 = 5: 100 full"; break;
        case 0x200: r.xif = 0x1; r.tx = 0x006; r.speed = 10;   r.fd = 1; r.why = "0x19 bits 10-8 = 2: 10 full"; break;
        case 0x100: r.xif = 0x5; r.tx = 0x000; r.speed = 10;   r.fd = 0; r.why = "0x19 bits 10-8 = 1: 10 half"; break;
        case 0x300: r.xif = 0x5; r.tx = 0x000; r.speed = 100;  r.fd = 0; r.why = "0x19 bits 10-8 = 3: 100 half (the default arm)"; break;
        case 0x400: r.xif = 0x5; r.tx = 0x000; r.speed = 100;  r.fd = 0; r.why = "0x19 bits 10-8 = 4: 100T4 (the default arm)"; break;
        default:    r.xif = 0x5; r.tx = 0x000; r.speed = 0;    r.fd = 0; r.why = "0x19 bits 10-8 = 0: nothing resolved (the default arm)"; break;
        }
        return r;
    }
    if (flags == 0 || flags == 0x10) {
        r.modelled = true;
        if (!p->have[0x18]) { r.why = "register 0x18 not read"; return r; }
        r.known = true;
        switch (p->v[0x18] & 3) {
        case 0:  r.xif = 0x5; r.tx = 0x000; r.speed = 10;  r.fd = 0; r.why = "0x18 bits 1-0 = 0: 10 half"; break;
        case 2:  r.xif = 0x5; r.tx = 0x000; r.speed = 100; r.fd = 0; r.why = "0x18 bits 1-0 = 2: 100 half"; break;
        default: r.xif = 0x1; r.tx = 0x006; r.speed = (p->v[0x18] & 2) ? 100 : 10; r.fd = 1;
                 r.why = (p->v[0x18] & 2) ? "0x18 bits 1-0 = 3: 100 full" : "0x18 bits 1-0 = 1: 10 full"; break;
        }
        return r;
    }
    r.why = "the Marvell and LXT paths (register 0x11) were not read in the disassembly";
    return r;
}

/* ---- field decodes ---- */
static const char *const kBmcr[16] = { 0, 0, 0, 0, 0, 0, "SPEED_MSB", "COLTEST", "FULLDPLX", "ANRESTART",
                                       "ISOLATE", "PDOWN", "ANENABLE", "SPEED_LSB", "LOOPBACK", "RESET" };
static const char *const kBmsr[16] = { "ERCAP", "JABBER", "LSTATUS", "ANABLE", "RFAULT", "ANCOMP", "MFPS", 0,
                                       "ESTATEN", "100T2HD", "100T2FD", "10HD", "10FD", "100HD", "100FD", "100T4" };
static const char *const kAdv[16]  = { 0, 0, 0, 0, 0, "10HD", "10FD", "100HD", "100FD", "100T4", "PAUSE",
                                       "ASYM_PAUSE", 0, "RFAULT", "ACK", "NPAGE" };
static const char *const kAner[16] = { "LP_AN_ABLE", "PAGE_RCVD", "NP_ABLE", "LP_NP_ABLE", "PAR_DET_FAULT",
                                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static const char *const kGbcr[16] = { 0, 0, 0, 0, 0, 0, 0, 0, "ADV_1000HD", "ADV_1000FD", "MULTIPORT",
                                       "MS_VALUE_MASTER", "MS_MANUAL", 0, 0, 0 };
static const char *const kGbsr[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "LP_1000HD", "LP_1000FD", "REMOTE_RX_OK",
                                       "LOCAL_RX_OK", "MS_RESOLVED_MASTER", "MS_FAULT" };
static const char *const kGbesr[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "1000T_HD", "1000T_FD",
                                        "1000X_HD", "1000X_FD" };
/* Broadcom BCM54xx aux status summary (0x19): bits 10-8 are the resolved mode (Linux's
 * BCM5400_AUXSTATUS_LINKMODE_MASK 0x0700, shift 8); the other names are Broadcom's for the BCM54xx family. */
static const char *const kBcmAux[16] = { "PAUSE_TX", "PAUSE_RX", "LINK", "LP_NP_ABLE", "LP_AN_ABLE", "PAGE_RCVD",
                                         "RFAULT", "PAR_DET_FAULT", 0, 0, 0, "AN_NP_WAIT", "AN_ABILITY_DET",
                                         "AN_ACK_DET", "AN_COMPLETE_ACK", "AN_COMPLETE" };
static const char *const kHcd[8] = { "none", "10 half", "10 full", "100TX half", "100T4", "100TX full",
                                     "1000T half", "1000T full" };

static void PhyRegLine(const char *ind, const Phy *p, int reg, int fam)
{
    char   f[400];
    UInt16 v = p->v[reg];
    f[0] = 0;
    switch (reg) {
    case 0x00: {
        int spd = ((v & 0x0040) ? 2 : 0) | ((v & 0x2000) ? 1 : 0);
        char g[160];
        Flags(g, (int)sizeof(g), v, kBmcr, 16);
        snprintf(f, sizeof(f), "BMCR: %s; forced speed bits = %s (used only with ANENABLE clear)", g,
                 spd == 2 ? "1000" : spd == 1 ? "100" : spd == 0 ? "10" : "reserved");
        break; }
    case 0x01: { char g[160]; Flags(g, (int)sizeof(g), v, kBmsr, 16); snprintf(f, sizeof(f), "BMSR: %s", g); break; }
    case 0x02: snprintf(f, sizeof(f), "ID 1 (OUI bits 3-18)"); break;
    case 0x03: snprintf(f, sizeof(f), "ID 2: OUI bits 19-24 0x%02X, model 0x%02X, revision %u",
                        (unsigned)(v >> 10), (unsigned)((v >> 4) & 0x3F), (unsigned)(v & 0xF)); break;
    case 0x04: { char g[160]; Flags(g, (int)sizeof(g), v & 0xFFE0, kAdv, 16);
                 snprintf(f, sizeof(f), "ANAR (this PHY offers): %s; selector %u", g, (unsigned)(v & 0x1F)); break; }
    case 0x05: { char g[160]; Flags(g, (int)sizeof(g), v & 0xFFE0, kAdv, 16);
                 snprintf(f, sizeof(f), "ANLPAR (the switch offers): %s; selector %u", g, (unsigned)(v & 0x1F)); break; }
    case 0x06: { char g[160]; Flags(g, (int)sizeof(g), v, kAner, 16); snprintf(f, sizeof(f), "ANER: %s", g); break; }
    case 0x07: snprintf(f, sizeof(f), "AN next page transmit"); break;
    case 0x08: snprintf(f, sizeof(f), "AN link partner next page"); break;
    case 0x09: { char g[160]; Flags(g, (int)sizeof(g), v, kGbcr, 16);
                 snprintf(f, sizeof(f), "1000BASE-T control (register 9): %s; test mode %u", g, (unsigned)(v >> 13)); break; }
    case 0x0A: { char g[160]; Flags(g, (int)sizeof(g), v & 0xFC00, kGbsr, 16);
                 snprintf(f, sizeof(f), "1000BASE-T status: %s; idle errors %u", g, (unsigned)(v & 0xFF)); break; }
    case 0x0F: { char g[160]; Flags(g, (int)sizeof(g), v, kGbesr, 16);
                 snprintf(f, sizeof(f), "extended status: %s", g); break; }
    default:
        if (fam == FAM_BCM_GIG && reg == 0x19) {
            char g[160];
            Flags(g, (int)sizeof(g), v & 0xF8FF, kBcmAux, 16);
            snprintf(f, sizeof(f), "aux status summary: resolved %s (bits 10-8, as Linux and the ROM read them); "
                     "the other bits by Broadcom's BCM54xx names, not checked against a source: %s", kHcd[(v >> 8) & 7], g);
        } else if (fam == FAM_BCM_GIG && reg == 0x18) {
            snprintf(f, sizeof(f), "aux control (shadow %u selected); the ROM's no-class path reads bits 1-0 = %u "
                     "as a BCM5221 status: %s", (unsigned)(v & 7), (unsigned)(v & 3),
                     (v & 3) == 0 ? "10 half" : (v & 3) == 2 ? "100 half" : (v & 2) ? "100 full" : "10 full");
        } else if (fam == FAM_BCM_FE && reg == 0x18) {
            snprintf(f, sizeof(f), "aux control/status: speed %s, %s duplex (bit 1 = 100, bit 0 = full)",
                     (v & 2) ? "100" : "10", (v & 1) ? "full" : "half");
        } else if (fam == FAM_MARVELL && reg == 0x11) {
            snprintf(f, sizeof(f), "PHY specific status: %s, speed %s, %s duplex%s%s",
                     (v & 0x0800) ? "RESOLVED" : "not resolved",
                     ((v >> 14) & 3) == 2 ? "1000" : ((v >> 14) & 3) == 1 ? "100" : ((v >> 14) & 3) == 0 ? "10" : "reserved",
                     (v & 0x2000) ? "full" : "half", (v & 0x0008) ? ", TX_PAUSE" : "", (v & 0x0004) ? ", RX_PAUSE" : "");
        } else snprintf(f, sizeof(f), "(vendor register; its fields are not decoded here)");
        break;
    }
    LogF("%s0x%02X = 0x%04X  %s", ind, reg, v, f);
}

/* The link as the PHY resolved it. */
typedef struct { Boolean known; int speed, fd; const char *src; } LinkMode;

static LinkMode PhyOwnMode(const Phy *p)
{
    LinkMode m;
    int      fam = PhyFamily(p->v[2]);
    memset(&m, 0, sizeof(m));
    if (fam == FAM_BCM_GIG && p->have[0x19]) {
        static const int sp[8] = { 0, 10, 10, 100, 100, 100, 1000, 1000 };
        static const int fd[8] = { 0, 0, 1, 0, 0, 1, 0, 1 };
        int h = (p->v[0x19] >> 8) & 7;
        if (h) { m.known = true; m.speed = sp[h]; m.fd = fd[h]; }
        m.src = "its aux status 0x19";
    } else if (fam == FAM_MARVELL && p->have[0x11]) {
        UInt16 v = p->v[0x11];
        if ((v & 0x0800) && ((v >> 14) & 3) != 3) {
            m.known = true;
            m.speed = ((v >> 14) & 3) == 2 ? 1000 : ((v >> 14) & 3) == 1 ? 100 : 10;
            m.fd = (v & 0x2000) != 0;
        }
        m.src = "its PHY specific status 0x11";
    } else if (fam == FAM_BCM_FE && p->have[0x18]) {
        m.known = true;
        m.speed = (p->v[0x18] & 2) ? 100 : 10;
        m.fd = (p->v[0x18] & 1) != 0;
        m.src = "its aux status 0x18";
    }
    return m;
}

/* The link from the two advertisements (the standard's priority: 1000 full, 1000 half, 100 full, 100T4,
 * 100 half, 10 full, 10 half), when auto-negotiation has completed. */
static LinkMode PhyAdvMode(const Phy *p)
{
    LinkMode m;
    memset(&m, 0, sizeof(m));
    m.src = "the advertisements (4 with 5, 9 with 0x0A)";
    if (!p->have[1] || !(p->v[1] & 0x0020) || !p->have[4] || !p->have[5]) return m;
    if (p->have[9] && p->have[0x0A]) {
        if ((p->v[9] & 0x0200) && (p->v[0x0A] & 0x0800)) { m.known = true; m.speed = 1000; m.fd = 1; return m; }
        if ((p->v[9] & 0x0100) && (p->v[0x0A] & 0x0400)) { m.known = true; m.speed = 1000; m.fd = 0; return m; }
    }
    {
        UInt16 c = (UInt16)(p->v[4] & p->v[5]);
        m.known = true;
        if (c & 0x0100)      { m.speed = 100; m.fd = 1; }
        else if (c & 0x0200) { m.speed = 100; m.fd = 0; }
        else if (c & 0x0080) { m.speed = 100; m.fd = 0; }
        else if (c & 0x0040) { m.speed = 10;  m.fd = 1; }
        else if (c & 0x0020) { m.speed = 10;  m.fd = 0; }
        else m.known = false;
    }
    return m;
}

/* ---- the GMAC's own registers (Linux v6.12 drivers/net/ethernet/sun/sungem.h) ---- */
static const char *const kXif[8]   = { "OE", "LBCK", "DISE", "GMII", "MBOE", "LLED", "FLED", 0 };
static const char *const kTxCfg[16] = { "ENAB", "ICS", "ICOLL", "EIPG0", "NGU", "NGUL", "NBO", "SD", "NFCS", "TCE",
                                        0, 0, 0, 0, 0, 0 };
static const char *const kRxCfg[16] = { "ENAB", "SPAD", "SFCS", "PROM", "PGRP", "HFE", "AFE", "DDE", "RCE",
                                        0, 0, 0, 0, 0, 0, 0 };
static const char *const kMcCfg[8] = { "SPE", "RPE", "PMC", 0, 0, 0, 0, 0 };
static const char *const kDmode[8] = { "SM", "ESM", "MGM", "GMOE", 0, 0, 0, 0 };
static const char *const kPcsCfg[8] = { "ENABLE", "SDO", "SDL", 0, 0, "TO", 0, 0 };

/* The MAC's mode, from XIF and TX MAC config. */
typedef struct { Boolean gmii, fdKnown; int fd; } MacMode;
static MacMode MacModeOf(UInt32 xif, UInt32 tx)
{
    MacMode m;
    m.gmii = (xif & 0x8) != 0;
    m.fdKnown = (tx & 6) == 6 || (tx & 6) == 0;
    m.fd = (tx & 6) == 6;
    return m;
}


/* ==== 3. the verdict ======================================================================================== */

/* The link the probe compares the MAC with: the PHY's own register when it has one, else the advertisements. */
static LinkMode LinkToUse(const Phy *p)
{
    LinkMode own = PhyOwnMode(p);
    return own.known ? own : PhyAdvMode(p);
}

/* MATCH when the MAC runs the link's speed class (GMII for 1000, MII for 10/100) and its duplex. Compared only
 * with the link up (BMSR bit 2, the second read) and its mode known. */
typedef struct { Boolean compared, speedOK, dupOK; } LinkCheck;
static LinkCheck CheckLink(const Phy *p, UInt32 xif, UInt32 tx)
{
    LinkCheck c;
    LinkMode  use = LinkToUse(p);
    MacMode   mm  = MacModeOf(xif, tx);
    memset(&c, 0, sizeof(c));
    if (!use.known || !p->have[1] || !(p->v[1] & 0x0004)) return c;
    c.compared = true;
    c.speedOK  = (use.speed == 1000) == (mm.gmii != 0);
    c.dupOK    = mm.fdKnown && (use.fd != 0) == (mm.fd != 0);
    return c;
}

/* Does the MAC hold what the disassembly says the ROM's link routine writes for this PHY? XIF bits 0-3 and the
 * TX MAC's duplex and carrier-extension bits (ICS, ICOLL, TCE): its enable bit is not the routine's. */
static Boolean RomMatches(const RomPred *pr, UInt32 xif, UInt32 tx)
{
    return pr->modelled && pr->known && (xif & 0xF) == pr->xif && (tx & 0x206) == pr->tx;
}

/* The patch the ROM's table needs, as one line. */
static void PatchAdvice(const Phy *p, char *out, int cap)
{
    int fam = PhyFamily(p->v[2]);
    if (RomClassOf(p->v[3])) {
        snprintf(out, (size_t)cap, "none to the table: the ROM's driver knows this PHY (ID 2 0x%04X)", p->v[3] & 0xFFF0);
        return;
    }
    switch (fam) {
    case FAM_BCM_GIG:
        snprintf(out, (size_t)cap, "add ID 2 0x%04X to the driver's table as the BCM5421 class (flags 0x120), the "
                 "class whose set-up Linux shares with the BCM5461/5462", p->v[3] & 0xFFF0);
        break;
    case FAM_MARVELL:
        snprintf(out, (size_t)cap, "add ID 2 0x%04X to the driver's table as the Marvell class (flags 0x400)",
                 p->v[3] & 0xFFF0);
        break;
    default:
        snprintf(out, (size_t)cap, "no class in the driver's table fits %s (ID 2 0x%04X)", FamilyName(fam),
                 p->v[3] & 0xFFF0);
        break;
    }
}

#endif /* PROBE_LOGIC_H */
