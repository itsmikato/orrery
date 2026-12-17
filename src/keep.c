/* SPDX-License-Identifier: GPL-3.0-only */
/* What keeps itself while the instrument is off, without SAVE: the loop (what is in it is src/app.c's). It must go
 * into the flash while it plays, and it must not put at risk what SAVE keeps. So it has an area of its own, a few
 * slots of KEEP_SLOT bytes, and is written the way h1 (jakehandy/h1, MIT) writes its loop:
 *
 *   - a record goes into erased flash, a page at a time (short); its first page, with the header, last. So a
 *     record cut off by a power-off has no header, and the one before it counts
 *   - the next record goes after it, in the same slot while there is room, then in an erased one
 *   - erasing stops the sound for some hundredths of a second: only while nothing sounds (the app says when), and
 *     never the slot with the newest record
 *
 * A record names the store it belongs to (base): a SAVE, a factory reset, a restore from a computer or an older
 * orrery changes the store, and the record is no longer looked at. */
#define KEEP_PAGE 256u
#define KEEP_SLOT 0x2000u
#define KEEP_PAGES (KEEP_SLOT / KEEP_PAGE)
#define KEEP_SLOTS (KEEP_SIZE / KEEP_SLOT)
#define KEEP_MAGIC 0x314C524Fu            /* "ORL1": what is kept laid out another way takes another number */
typedef struct {
    uint32_t magic, seq;
    uint16_t size, len;                   /* of what is kept; of its packed bytes, which follow this */
    uint32_t base, hash, empty;           /* the store it belongs to; the crc of what is kept; nothing worth keeping in it */
    uint32_t crc;                         /* of all this before it, and the packed bytes */
} keep_head_t;
static struct {
    uint8_t fill[KEEP_SLOTS];             /* pages in use, from the slot's start */
    uint8_t have, slot, page;             /* the newest record, and where it is */
    keep_head_t head;
    uint8_t busy, to_slot, to_page, pages, left;   /* the one being written: its pages, how many are still to go */
    uint8_t er_slot, er_left;             /* the slot being erased: its sectors still to go */
    uint8_t buf[KEEP_SLOT] __attribute__((aligned(4)));
} keep;

static uint32_t keep_crc(uint32_t c, const void *p, uint32_t n)
{
    static const uint32_t T[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    const uint8_t *b = p;
    c = ~c;
    while (n--) {
        c ^= *b++;
        c = c >> 4 ^ T[c & 15u];
        c = c >> 4 ^ T[c & 15u];
    }
    return ~c;
}
/* packed: a run of zeros is a zero and how many (1..255); the rest as it is. 0: no room */
static uint32_t keep_pack(uint8_t *d, uint32_t room, const uint8_t *s, uint32_t n)
{
    uint32_t i = 0, o = 0, r;
    while (i < n) {
        if (o + 2u > room)
            return 0;
        d[o++] = s[i];
        if (s[i++])
            continue;
        for (r = 1; i < n && r < 255u && !s[i]; r++)
            i++;
        d[o++] = (uint8_t)r;
    }
    return o;
}
static int keep_unpack(uint8_t *d, uint32_t n, const uint8_t *s, uint32_t len)   /* 1: exactly n bytes */
{
    uint32_t i = 0, o = 0, r;
    while (i < len) {
        if (s[i]) {
            if (o >= n)
                return 0;
            d[o++] = s[i++];
            continue;
        }
        if (i + 1u >= len)
            return 0;
        r = s[i + 1u];
        i += 2u;
        if (!r || r > n - o)
            return 0;
        while (r--)
            d[o++] = 0;
    }
    return o == n;
}
static uint32_t keep_need(uint32_t len) { return ((uint32_t)sizeof(keep_head_t) + len + KEEP_PAGE - 1u) / KEEP_PAGE; }
/* the record at a page, into keep.buf: 1 when it is whole */
static int keep_get(uint32_t slot, uint32_t page)
{
    keep_head_t h;
    uint32_t at = slot * KEEP_SLOT + page * KEEP_PAGE;
    if (hal_keep_read(&h, at, sizeof h) || h.magic != KEEP_MAGIC || page + keep_need(h.len) > KEEP_PAGES)
        return 0;
    if (hal_keep_read(keep.buf, at, (uint32_t)sizeof h + h.len))
        return 0;
    return keep_crc(keep_crc(0, keep.buf, (uint32_t)sizeof h - 4u), keep.buf + sizeof h, h.len) == h.crc;
}
/* at the start: what is in the slots, and the newest record */
static void keep_scan(void)
{
    uint32_t s, p, i, used;
    keep_head_t h;
    memset(&keep, 0, sizeof keep);
    for (s = 0; s < KEEP_SLOTS; s++) {
        for (used = KEEP_PAGES; used; used--) {   /* from its end: the last page with something in it */
            if (hal_keep_read(keep.buf, s * KEEP_SLOT + (used - 1u) * KEEP_PAGE, KEEP_PAGE))
                break;
            for (i = 0; i < KEEP_PAGE && keep.buf[i] == 0xFFu; i++)
                ;
            if (i < KEEP_PAGE)
                break;
        }
        keep.fill[s] = (uint8_t)used;
        for (p = 0; p < used;) {
            if (!keep_get(s, p)) {
                p++;
                continue;
            }
            memcpy(&h, keep.buf, sizeof h);
            if (!keep.have || (int32_t)(h.seq - keep.head.seq) > 0) {
                keep.have = 1;
                keep.slot = (uint8_t)s;
                keep.page = (uint8_t)p;
                keep.head = h;
            }
            p += keep_need(h.len);
        }
    }
}
/* the newest record's contents: 1 when they are there, whole, and n bytes */
static int keep_load(void *d, uint32_t n)
{
    return keep.have && keep.head.size == n && keep_get(keep.slot, keep.page) &&
           keep_unpack(d, n, keep.buf + sizeof(keep_head_t), keep.head.len) && keep_crc(0, d, n) == keep.head.hash;
}
static uint32_t keep_free(void)           /* erased slots */
{
    uint32_t s, n = 0;
    for (s = 0; s < KEEP_SLOTS; s++)
        n += !keep.fill[s];
    return n;
}
/* n bytes to be kept: taken as they are now; keep_step writes them. 0: no room now (or still busy with the last) */
static int keep_begin(const void *d, uint32_t n, uint32_t hash, uint32_t base, uint32_t empty)
{
    keep_head_t h;
    uint32_t s = keep.slot, need;
    if (keep.busy)
        return 0;
    memset(keep.buf, 0xFF, sizeof keep.buf);
    memset(&h, 0, sizeof h);
    h.magic = KEEP_MAGIC;
    h.seq = keep.have ? keep.head.seq + 1u : 1u;
    h.size = (uint16_t)n;
    h.len = (uint16_t)keep_pack(keep.buf + sizeof h, (uint32_t)(sizeof keep.buf - sizeof h), d, n);
    if (!h.len)
        return 0;
    h.hash = hash;
    h.base = base;
    h.empty = empty;
    h.crc = keep_crc(keep_crc(0, &h, (uint32_t)sizeof h - 4u), keep.buf + sizeof h, h.len);
    memcpy(keep.buf, &h, sizeof h);
    need = keep_need(h.len);
    if (!keep.have || keep.fill[s] + need > KEEP_PAGES)
        for (s = 0; s < KEEP_SLOTS && (keep.fill[s] || (keep.er_left && s == keep.er_slot)); s++)
            ;
    if (s >= KEEP_SLOTS)
        return 0;
    keep.to_slot = (uint8_t)s;
    keep.to_page = keep.fill[s];
    keep.pages = keep.left = (uint8_t)need;
    keep.fill[s] = (uint8_t)(keep.fill[s] + need);
    keep.busy = 1;
    return 1;
}
/* a page of it: the first one last. 1: done and read back; -1: it did not go in; 0: more to come */
static int keep_step(void)
{
    uint32_t k;
    if (!keep.busy)
        return 0;
    k = keep.left == 1u ? 0u : keep.pages - keep.left + 1u;
    if (hal_keep_prog(keep.to_slot * KEEP_SLOT + (keep.to_page + k) * KEEP_PAGE, keep.buf + k * KEEP_PAGE)) {
        keep.busy = 0;
        return -1;
    }
    if (--keep.left)
        return 0;
    keep.busy = 0;
    if (!keep_get(keep.to_slot, keep.to_page))
        return -1;
    keep.have = 1;
    keep.slot = keep.to_slot;
    keep.page = keep.to_page;
    memcpy(&keep.head, keep.buf, sizeof keep.head);
    return 1;
}
/* while nothing sounds: a sector of a slot that is done with. 1: there was one */
static int keep_erase(void)
{
    uint32_t s;
    if (!keep.er_left) {
        for (s = 0; s < KEEP_SLOTS && (!keep.fill[s] || (keep.have && s == keep.slot) || (keep.busy && s == keep.to_slot)); s++)
            ;
        if (s >= KEEP_SLOTS)
            return 0;
        keep.er_slot = (uint8_t)s;
        keep.er_left = KEEP_SLOT / 0x1000u;
    }
    if (hal_keep_erase(keep.er_slot * KEEP_SLOT + (keep.er_left - 1u) * 0x1000u)) {
        keep.er_left = 0;                 /* (tried again later) */
        return 1;
    }
    if (!--keep.er_left)
        keep.fill[keep.er_slot] = 0;
    return 1;
}
