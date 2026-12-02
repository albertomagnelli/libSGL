/* GPOS/kern parser adapted from ttf2mesh (MIT). */
/* Copyright (c) 2020 Sergey Fetisov <fsenok@gmail.com> */
#include "GposKerning.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------- Kerning: 'kern' und 'GPOS' ----------------------- */
/*
 * Liest Unterschneidungen aus der klassischen 'kern'-Tabelle (MS-Version 0 und
 * Apple-Version 1.0, jeweils Format 0) sowie aus 'GPOS' (Lookup-Typ 2,
 * Format 1 und 2, inklusive Erweiterungs-Lookups vom Typ 9). Vorrang hat GPOS:
 * liefert GPOS Kerning, wird die alte 'kern'-Tabelle ignoriert (so hält es auch
 * HarfBuzz).
 *
 * Grenzen dieser Ausbaustufe:
 *  - 'kern' Format 2 (Klassenmatrix der alten MS-Variante) wird übersprungen
 *  - GPOS: nur Merkmal 'kern'; Skript-/Sprachauswahl und MarkFilteringSet
 *    werden nicht ausgewertet
 *  - doppelte Paare behalten den ersten Treffer (Reihenfolge = Priorität)
 */

typedef struct kern_pair_s
{
    uint32_t key;      /* (linker Glyph << 16) | rechter Glyph */
    int16_t value;     /* Anpassung des Vorschubs in Font-Einheiten */
    uint16_t lookup;   /* Index des GPOS-Lookups */
    uint16_t order;    /* laufende Nummer der Subtabella innerhalb des Lookups */
} kern_pair_t;

typedef struct kern_class_s
{
    int nglyphs;
    int n1;            /* Anzahl Klassen des ersten Glyphen */
    int n2;            /* Anzahl Klassen des zweiten Glyphen */
    uint16_t *class1;  /* [nglyphs], 0xFFFF = vom Coverage nicht erfasst */
    uint16_t *class2;  /* [nglyphs] */
    int16_t *values;   /* [n1 * n2], XAdvance */
    int lookup;
    int order;
} kern_class_t;

typedef struct kern_data_s
{
    int npairs;
    int apairs;
    kern_pair_t *pairs;
    int nclasses;
    int aclasses;
    kern_class_t *classes;
    int maxlookup;
} kern_data_t;

static uint16_t k_u16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static int16_t k_i16(const uint8_t *p)
{
    return (int16_t)k_u16(p);
}

static uint32_t k_u32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) |
           (uint32_t)p[3];
}

/* Größe eines ValueRecord in Bytes (2 Byte je gesetztem Feld) */
static int k_value_size(int format)
{
    int count = 0;
    int bit;
    for (bit = 0; bit < 8; bit++)
        if (format & (1 << bit)) count++;
    return count * 2;
}

/* XAdvance aus einem ValueRecord (Feld 0x0004) */
static int k_x_advance(const uint8_t *rec, int format)
{
    int skip = 0;
    if (!(format & 0x0004)) return 0;
    if (format & 0x0001) skip += 2;
    if (format & 0x0002) skip += 2;
    return k_i16(rec + skip);
}

/* Index eines Glyphen in einer Coverage-Tabelle, -1 wenn nicht enthalten */
static int k_coverage_index(const uint8_t *cov, int glyph)
{
    int count;
    int lo, hi;
    const int format = k_u16(cov);
    if (format == 1)
    {
        count = k_u16(cov + 2);
        for (lo = 0; lo < count; lo++)
            if (k_u16(cov + 4 + lo * 2) == glyph) return lo;
        return -1;
    }
    if (format != 2) return -1;
    count = k_u16(cov + 2);
    lo = 0;
    hi = count - 1;
    while (lo <= hi)
    {
        const int mid = (lo + hi) / 2;
        const uint8_t *rec = cov + 4 + mid * 6;
        const int start = k_u16(rec);
        const int end = k_u16(rec + 2);
        if (glyph < start) hi = mid - 1;
        else if (glyph > end) lo = mid + 1;
        else return k_u16(rec + 4) + (glyph - start);
    }
    return -1;
}

/* Glyph zu einem Coverage-Index (Umkehrung von k_coverage_index) */
static int k_coverage_glyph(const uint8_t *cov, int index)
{
    int i, count;
    const int format = k_u16(cov);
    if (index < 0) return -1;
    if (format == 1)
    {
        count = k_u16(cov + 2);
        return (index < count) ? k_u16(cov + 4 + index * 2) : -1;
    }
    if (format != 2) return -1;
    count = k_u16(cov + 2);
    for (i = 0; i < count; i++)
    {
        const uint8_t *rec = cov + 4 + i * 6;
        const int start = k_u16(rec);
        const int end = k_u16(rec + 2);
        const int first = k_u16(rec + 4);
        if (index >= first && index <= first + (end - start)) return start + (index - first);
    }
    return -1;
}

/* Klasse eines Glyphen (ClassDef Format 1 und 2), Vorgabe 0 */
static int k_class(const uint8_t *def, int glyph)
{
    int count, lo, hi;
    if (def == NULL) return 0;
    if (k_u16(def) == 1)
    {
        const int start = k_u16(def + 2);
        count = k_u16(def + 4);
        if (glyph < start || glyph >= start + count) return 0;
        return k_u16(def + 6 + (glyph - start) * 2);
    }
    count = k_u16(def + 2);
    lo = 0;
    hi = count - 1;
    while (lo <= hi)
    {
        const int mid = (lo + hi) / 2;
        const uint8_t *rec = def + 4 + mid * 6;
        const int start = k_u16(rec);
        const int end = k_u16(rec + 2);
        if (glyph < start) hi = mid - 1;
        else if (glyph > end) lo = mid + 1;
        else return k_u16(rec + 4);
    }
    return 0;
}

static int k_add_pair(kern_data_t *kd, int lookup, int order, int left, int right, int value)
{
    if (value == 0) return 1;
    if (kd->npairs == kd->apairs)
    {
        const int capacity = kd->apairs ? kd->apairs * 2 : 512;
        kern_pair_t *grown = (kern_pair_t *)realloc(kd->pairs, (size_t)capacity * sizeof(kern_pair_t));
        if (grown == NULL) return 0;
        kd->pairs = grown;
        kd->apairs = capacity;
    }
    kd->pairs[kd->npairs].key = ((uint32_t)left << 16) | (uint32_t)(right & 0xFFFF);
    kd->pairs[kd->npairs].value = (int16_t)value;
    kd->pairs[kd->npairs].lookup = (uint16_t)lookup;
    kd->pairs[kd->npairs].order = (uint16_t)order;
    kd->npairs++;
    if (lookup > kd->maxlookup) kd->maxlookup = lookup;
    return 1;
}

static int k_compare_pairs(const void *a, const void *b)
{
    const kern_pair_t *left = (const kern_pair_t *)a;
    const kern_pair_t *right = (const kern_pair_t *)b;
    if (left->key != right->key) return left->key < right->key ? -1 : 1;
    if (left->lookup != right->lookup) return left->lookup < right->lookup ? -1 : 1;
    return left->order < right->order ? -1 : (left->order > right->order);
}

static void k_sort_pairs(kern_data_t *kd)
{
    int i, write;
    if (kd->npairs < 2) return;
    qsort(kd->pairs, (size_t)kd->npairs, sizeof(kern_pair_t), k_compare_pairs);
    write = 0;
    for (i = 1; i < kd->npairs; i++)
        if (kd->pairs[i].key != kd->pairs[write].key ||
            kd->pairs[i].lookup != kd->pairs[write].lookup)
            kd->pairs[++write] = kd->pairs[i];
    kd->npairs = write + 1;
}

/* PairPos Format 1: explizite Paarlisten */
static void k_pair_pos1(kern_data_t *kd, const uint8_t *sub, int lookup, int order)
{
    const uint8_t *cov = sub + k_u16(sub + 2);
    const int vf1 = k_u16(sub + 4);
    const int vf2 = k_u16(sub + 6);
    const int count = k_u16(sub + 8);
    const int recsize = 2 + k_value_size(vf1) + k_value_size(vf2);
    int i, entry;
    for (i = 0; i < count; i++)
    {
        const uint8_t *set = sub + k_u16(sub + 10 + i * 2);
        const int entries = k_u16(set);
        const int left = k_coverage_glyph(cov, i);
        if (left < 0) continue;
        for (entry = 0; entry < entries; entry++)
        {
            const uint8_t *rec = set + 2 + (size_t)entry * recsize;
            k_add_pair(kd, lookup, order, left, k_u16(rec), k_x_advance(rec + 2, vf1));
        }
    }
}

/* PairPos Format 2: Klassenmatrix, wird als Tabelle für Abfragen behalten */
static void k_pair_pos2(kern_data_t *kd, const uint8_t *sub, int nglyphs, int lookup, int order)
{
    const uint8_t *cov = sub + k_u16(sub + 2);
    const uint8_t *def1 = k_u16(sub + 8) ? sub + k_u16(sub + 8) : NULL;
    const uint8_t *def2 = k_u16(sub + 10) ? sub + k_u16(sub + 10) : NULL;
    const int vf1 = k_u16(sub + 4);
    const int vf2 = k_u16(sub + 6);
    const int n1 = k_u16(sub + 12);
    const int n2 = k_u16(sub + 14);
    const int recsize = k_value_size(vf1) + k_value_size(vf2);
    const uint8_t *matrix = sub + 16;
    kern_class_t *kc;
    int i, j;

    if (n1 <= 0 || n2 <= 0 || nglyphs <= 0) return;
    if (kd->nclasses == kd->aclasses)
    {
        const int capacity = kd->aclasses ? kd->aclasses * 2 : 4;
        kern_class_t *grown =
            (kern_class_t *)realloc(kd->classes, (size_t)capacity * sizeof(kern_class_t));
        if (grown == NULL) return;
        kd->classes = grown;
        kd->aclasses = capacity;
    }

    kc = &kd->classes[kd->nclasses];
    memset(kc, 0, sizeof(kern_class_t));
    kc->nglyphs = nglyphs;
    kc->n1 = n1;
    kc->n2 = n2;
    kc->lookup = lookup;
    kc->order = order;
    kc->class1 = (uint16_t *)malloc((size_t)nglyphs * sizeof(uint16_t));
    kc->class2 = (uint16_t *)malloc((size_t)nglyphs * sizeof(uint16_t));
    kc->values = (int16_t *)malloc((size_t)n1 * (size_t)n2 * sizeof(int16_t));
    if (kc->class1 == NULL || kc->class2 == NULL || kc->values == NULL)
    {
        free(kc->class1);
        free(kc->class2);
        free(kc->values);
        return;
    }
    for (i = 0; i < nglyphs; i++)
    {
        kc->class1[i] = (k_coverage_index(cov, i) >= 0) ? (uint16_t)k_class(def1, i) : 0xFFFF;
        kc->class2[i] = (uint16_t)k_class(def2, i);
    }
    for (i = 0; i < n1; i++)
        for (j = 0; j < n2; j++)
            kc->values[i * n2 + j] =
                (int16_t)k_x_advance(matrix + (size_t)(i * n2 + j) * recsize, vf1);
    kd->nclasses++;
    if (lookup > kd->maxlookup) kd->maxlookup = lookup;
}

static void k_parse_lookup(kern_data_t *kd, const uint8_t *lookup, int nglyphs,
                           int lookup_index)
{
    const int type = k_u16(lookup);
    const int count = k_u16(lookup + 4);
    int i;
    for (i = 0; i < count; i++)
    {
        const uint8_t *sub = lookup + k_u16(lookup + 6 + i * 2);
        const uint8_t *target = sub;
        int inner = type;
        if (type == 9)
        {
            /* Erweiterung: substFormat, extensionLookupType, extensionOffset */
            inner = k_u16(sub + 2);
            target = sub + (int)k_u32(sub + 4);
        }
        if (inner != 2) continue;
        if (k_u16(target) == 1) k_pair_pos1(kd, target, lookup_index, i);
        else if (k_u16(target) == 2) k_pair_pos2(kd, target, nglyphs, lookup_index, i);
    }
}

static void k_parse_gpos(kern_data_t *kd, const uint8_t *tab, int size, int nglyphs)
{
    const int featureOff = k_u16(tab + 6);
    const int lookupOff = k_u16(tab + 8);
    const uint8_t *features;
    const uint8_t *lookups;
    int featureCount, lookupCount, f;
    if (size < 10 || k_u16(tab) != 1 || featureOff == 0 || lookupOff == 0) return;
    features = tab + featureOff;
    lookups = tab + lookupOff;
    featureCount = k_u16(features);
    lookupCount = k_u16(lookups);
    for (f = 0; f < featureCount; f++)
    {
        const uint8_t *rec = features + 2 + (size_t)f * 6;
        const uint8_t *feature;
        int n, j;
        if (k_u32(rec) != 0x6B65726Eu) continue; /* 'kern' */
        feature = features + k_u16(rec + 4);
        n = k_u16(feature + 2);
        for (j = 0; j < n; j++)
        {
            const int index = k_u16(feature + 4 + j * 2);
            if (index < 0 || index >= lookupCount) continue;
            k_parse_lookup(kd, lookups + k_u16(lookups + 2 + (size_t)index * 2), nglyphs,
                           index);
        }
    }
}

/* Format-0-Subtabelle der 'kern'-Tabelle ab dem Zählerfeld */
static void k_kern_format0(kern_data_t *kd, const uint8_t *p)
{
    const int count = k_u16(p);
    int i;
    for (i = 0; i < count; i++)
    {
        const uint8_t *rec = p + 8 + (size_t)i * 6; /* nPairs + 3 Suchfelder = 8 Byte */
        k_add_pair(kd, 0, 0, k_u16(rec), k_u16(rec + 2), k_i16(rec + 4));
    }
}

static void k_parse_kern_table(kern_data_t *kd, const uint8_t *tab, int size)
{
    int apple, nsub, offset, sub_index;
    if (size < 8) return;
    apple = (k_u32(tab) == 0x00010000u);
    if (!apple && k_u16(tab) != 0) return;
    nsub = apple ? (int)k_u32(tab + 4) : k_u16(tab + 2);
    offset = apple ? 8 : 4;
    for (sub_index = 0; sub_index < nsub && offset + 8 <= size; sub_index++)
    {
        const uint8_t *sub = tab + offset;
        int length, coverage;
        if (apple)
        {
            length = (int)k_u32(sub);
            coverage = k_u16(sub + 4);
            if (length <= 0) break;
            if (!(coverage & 0x8000)) k_kern_format0(kd, sub + 8);
        }
        else
        {
            const int format = (k_u16(sub + 4) >> 8) & 0xFF;
            length = k_u16(sub + 2);
            /* nur waagerecht, kein Minimum, kein Kreuzen */
            if (!(k_u16(sub + 4) & 0x0001) || (k_u16(sub + 4) & 0x0006))
            {
                offset += length;
                continue;
            }
            if (format == 0) k_kern_format0(kd, sub + 6);
        }
        offset += length;
    }
}

static void kern_release(void *data)
{
    kern_data_t *kd = (kern_data_t *)data;
    int i;
    if (kd == NULL) return;
    for (i = 0; i < kd->nclasses; i++)
    {
        free(kd->classes[i].class1);
        free(kd->classes[i].class2);
        free(kd->classes[i].values);
    }
    free(kd->classes);
    free(kd->pairs);
}

typedef struct GposKerning
{
    kern_data_t data;
} GposKerning;

static int gpos_find_table(const uint8_t *font, int size, uint32_t tag,
                           const uint8_t **table, int *length)
{
    int count, i;
    if (font == NULL || size < 12) return 0;
    count = k_u16(font + 4);
    if (count < 0 || 12 + count * 16 > size) return 0;
    for (i = 0; i < count; i++)
    {
        const uint8_t *record = font + 12 + i * 16;
        if (k_u32(record) == tag)
        {
            const uint32_t offset = k_u32(record + 8);
            const uint32_t tableLength = k_u32(record + 12);
            if (offset > (uint32_t)size || tableLength > (uint32_t)size - offset)
                return 0;
            *table = font + offset;
            *length = (int)tableLength;
            return 1;
        }
    }
    return 0;
}

GposKerning *GposKerning_Create(const uint8_t *font, int size, int numGlyphs)
{
    GposKerning *result;
    const uint8_t *table;
    int length;

    if (font == NULL || size <= 0 || numGlyphs <= 0) return NULL;
    result = (GposKerning *)calloc(1, sizeof(GposKerning));
    if (result == NULL) return NULL;

    if (gpos_find_table(font, size, 0x47504F53u, &table, &length)) /* GPOS */
        k_parse_gpos(&result->data, table, length, numGlyphs);
    if (result->data.npairs == 0 && result->data.nclasses == 0 &&
        gpos_find_table(font, size, 0x6B65726Eu, &table, &length)) /* kern */
        k_parse_kern_table(&result->data, table, length);
    k_sort_pairs(&result->data);
    return result;
}

void GposKerning_Destroy(GposKerning *kerning)
{
    if (kerning == NULL) return;
    kern_release(&kerning->data);
    free(kerning);
}

int GposKerning_Lookup(const GposKerning *kerning, int leftGlyph, int rightGlyph)
{
    enum { KERN_MAX_LOOKUPS = 32 };
    const kern_data_t *kd;
    uint32_t key;
    int bestOrder[KERN_MAX_LOOKUPS];
    int bestValue[KERN_MAX_LOOKUPS];
    int value = 0;
    int lo, hi, i, lookup;

    if (kerning == NULL || leftGlyph < 0 || rightGlyph < 0) return 0;
    kd = &kerning->data;
    if (kd->maxlookup >= KERN_MAX_LOOKUPS) return 0;

    for (i = 0; i <= kd->maxlookup; i++)
    {
        bestOrder[i] = 0x7FFFFFFF;
        bestValue[i] = 0;
    }

    key = ((uint32_t)leftGlyph << 16) | (uint32_t)(rightGlyph & 0xFFFF);
    lo = 0;
    hi = kd->npairs - 1;
    while (lo <= hi)
    {
        const int mid = (lo + hi) / 2;
        if (kd->pairs[mid].key < key) lo = mid + 1;
        else if (kd->pairs[mid].key > key) hi = mid - 1;
        else
        {
            int first = mid;
            int last = mid;
            while (first > 0 && kd->pairs[first - 1].key == key) first--;
            while (last + 1 < kd->npairs && kd->pairs[last + 1].key == key) last++;
            for (i = first; i <= last; i++)
            {
                const int slot = kd->pairs[i].lookup;
                if (kd->pairs[i].order < bestOrder[slot])
                {
                    bestOrder[slot] = kd->pairs[i].order;
                    bestValue[slot] = kd->pairs[i].value;
                }
            }
            break;
        }
    }

    for (i = 0; i < kd->nclasses; i++)
    {
        const kern_class_t *kc = &kd->classes[i];
        int slotValue;
        if (leftGlyph >= kc->nglyphs || rightGlyph >= kc->nglyphs) continue;
        if (kc->class1[leftGlyph] == 0xFFFF) continue;
        slotValue = kc->values[(int)kc->class1[leftGlyph] * kc->n2 +
                               (int)kc->class2[rightGlyph]];
        if (slotValue == 0) continue;
        if (kc->order < bestOrder[kc->lookup])
        {
            bestOrder[kc->lookup] = kc->order;
            bestValue[kc->lookup] = slotValue;
        }
    }

    for (lookup = 0; lookup <= kd->maxlookup; lookup++)
        value += bestValue[lookup];
    return value;
}
