/*
** check_qfs.c -- Check a QFS-T image for consistency (like fsck)
**
** CSC310 Operating Systems -- QFS-T starter code
**
** Usage:   ./check_qfs <image>
**
** Tests every rule in the spec's "Consistency" section and prints one line
** per problem found, starting with a tag that says which kind it is:
**
**     SUPERBLOCK   a superblock field disagrees with the image size
**     FAT          a FAT entry holds a value it can't hold (bad pointer)
**     DIRECTORY    an invalid or duplicate name, or a damaged unused entry
**     CHAIN        a file's chain is wrong: bad block, free block, loop,
**                  or a length that doesn't match the file's size
**     CROSSLINK    two files' chains share a block
**     LOST         blocks in use that belong to no file ("lost clusters")
**     COUNT        available_blocks or available_direntries is wrong
**
** The last line is "No problems found" or "<n> problem(s) found".
** Exit status: 0 = consistent, 1 = problems found, 2 = couldn't check.
**
** PROVIDED: reading the superblock, FAT, and directory yourself (not
** through qfst_open, which refuses damaged images), choosing a usable
** geometry, report(), the owner[] array, the summary line, and the exit
** status. YOURS: the five TODO sections, one per group of checks.
**
** check_qfs never changes the image: it opens it read-only. It also can't
** use qfst_open() from the library, because qfst_open() refuses images
** whose superblock is damaged -- exactly the images check_qfs must
** examine. So it reads the superblock, FAT, and directory itself.
*/

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "qfst.h"

static int problems = 0;

/*
** Report one problem, printf-style, with the tag first. The format
** attribute lets gcc check the arguments as it does for printf.
*/
__attribute__((format(printf, 2, 3)))
static void report(const char *tag, const char *fmt, ...)
{
    va_list ap;
    printf("%s: ", tag);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    problems++;
}

/* Is `b` a legal next-block value: a real block other than block 0? */
static int valid_block(uint32_t b, uint32_t N)
{
    return b >= 1 && b < N;
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <image>\n", argv[0]);
        return 2;
    }
    FILE *fp = fopen(argv[1], "rb");
    if (fp == NULL) {
        perror(argv[1]);
        return 2;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        perror(argv[1]);
        fclose(fp);
        return 2;
    }
    long size = ftell(fp);
    if (size < 0) {
        perror(argv[1]);
        fclose(fp);
        return 2;
    }

    /* ---------------- 1. Superblock ---------------- */
    qfst_superblock sb;
    if (fseek(fp, 0, SEEK_SET) != 0 || fread(&sb, sizeof(sb), 1, fp) != 1 ||
        sb.fs_type != QFST_MAGIC) {
        fprintf(stderr, "Error: %s is not a QFS image\n", argv[1]);
        fclose(fp);
        return 2;
    }
    if (sb.version != QFST_VERSION) {
        fprintf(stderr, "Error: %s is QFS version %u, not 2\n", argv[1],
                sb.version);
        fclose(fp);
        return 2;
    }

    uint16_t eB, eF, eN;                   /* expected from the size */
    int geom_ok = (qfst_geometry(size, &eB, &eF, &eN) == 0);
    if (!geom_ok) {
        report("SUPERBLOCK", "image size %ld is not a legal QFS-T size",
               size);
    } else {
        if (sb.bytes_per_block != eB)
            report("SUPERBLOCK", "bytes_per_block is %u, expected %u",
                   sb.bytes_per_block, eB);
        if (sb.fat_blocks != eF)
            report("SUPERBLOCK", "fat_blocks is %u, expected %u",
                   sb.fat_blocks, eF);
        if (sb.total_blocks != eN)
            report("SUPERBLOCK", "total_blocks is %u, expected %u",
                   sb.total_blocks, eN);
    }
    if (sb.total_direntries != QFST_NUM_ENTRIES)
        report("SUPERBLOCK", "total_direntries is %u, expected %u",
               sb.total_direntries, QFST_NUM_ENTRIES);

    /*
    ** Decide which geometry to check the rest with. Use the superblock's
    ** if it is usable (legal block size, FAT and data fit in the file);
    ** otherwise fall back to the values computed from the image size.
    */
    uint32_t B = sb.bytes_per_block, F = sb.fat_blocks, N = sb.total_blocks;
    int usable = (B == 512 || B == 1024 || B == 2048) && F > 0 && N >= 2 &&
                 N <= F * B / 2 &&
                 QFST_FAT_OFFSET + (long)(F + N) * B <= size;
    if (!usable) {
        if (!geom_ok) {
            printf("%d problem(s) found\n", problems);
            fclose(fp);
            return 1;                       /* nothing more can be checked */
        }
        B = eB;
        F = eF;
        N = eN;
        printf("(checking the rest using the geometry computed from the "
               "image size)\n");
    }

    /* ---------------- 2. FAT values ---------------- */
    uint32_t fat_entries = F * B / 2;
    uint16_t *fat = malloc((size_t)F * B);
    if (fat == NULL || fseek(fp, QFST_FAT_OFFSET, SEEK_SET) != 0 ||
        fread(fat, B, F, fp) != F) {
        fprintf(stderr, "Error: can't read the FAT\n");
        free(fat);
        fclose(fp);
        return 2;
    }

    if (fat[0] != QFST_FAT_RESERVED)
        report("FAT", "entry 0 is 0x%04x, expected 0x%04x",
               fat[0], QFST_FAT_RESERVED);
    for (uint32_t b = 1; b < N; b++) {
        if (fat[b] != QFST_FAT_FREE && fat[b] != QFST_FAT_END &&
            !valid_block(fat[b], N))
            report("FAT", "entry %u has impossible value 0x%04x",
                   b, fat[b]);
    }
    for (uint32_t b = N; b < fat_entries; b++) {
        if (fat[b] != 0)
            report("FAT", "entry %u past the last block is not zero", b);
    }

    /* ---------------- 6. Directory names ---------------- */
    qfst_direntry dir[QFST_NUM_ENTRIES];
    if (fseek(fp, QFST_DIR_OFFSET, SEEK_SET) != 0 ||
        fread(dir, sizeof(qfst_direntry), QFST_NUM_ENTRIES, fp) !=
            QFST_NUM_ENTRIES) {
        fprintf(stderr, "Error: can't read the directory\n");
        free(fat);
        fclose(fp);
        return 2;
    }

    int in_use[QFST_NUM_ENTRIES];
    uint32_t free_entries = 0;
    for (int i = 0; i < QFST_NUM_ENTRIES; i++) {
        const qfst_direntry *e = &dir[i];
        unsigned char first = (unsigned char)e->filename[0];
        in_use[i] = 0;
        if (first == QFST_ENTRY_UNUSED) {
            free_entries++;
            static const qfst_direntry zero_entry = {0};
            if (memcmp(e, &zero_entry, sizeof(*e)) != 0)
                report("DIRECTORY",
                       "entry %d is marked unused but is not all zero", i);
            continue;
        }
        if (first == QFST_ENTRY_DELETED) {
            free_entries++;
            continue;
        }
        in_use[i] = 1;

        /*
        ** Report an invalid name (no NUL in the 23 bytes, or
        ** !qfst_name_valid) and a name equal to an earlier in-use entry's.
        */
        const char *name_end = memchr(e->filename, '\0', sizeof(e->filename));
        if (name_end == NULL || !qfst_name_valid(e->filename))
            report("DIRECTORY", "entry %d has an invalid name", i);

        if (name_end != NULL) {
            for (int j = 0; j < i; j++) {
                if (!in_use[j])
                    continue;
                if (memchr(dir[j].filename, '\0',
                           sizeof(dir[j].filename)) != NULL &&
                    strcmp(e->filename, dir[j].filename) == 0) {
                    report("DIRECTORY",
                           "entry %d duplicates the name in entry %d",
                           i, j);
                    break;
                }
            }
        }
    }

    /* ---------------- 3 and 4. Chains and ownership ---------------- */
    /*
    ** owner[b] is the index of the entry whose chain includes block b,
    ** or -1. Walking each chain fills it in; a block that already has a
    ** different owner is cross-linked.
    */
    int *owner = malloc(N * sizeof(int));
    int *seen = malloc(N * sizeof(int));
    if (owner == NULL || seen == NULL) {
        perror("malloc");
        free(seen);
        free(owner);
        free(fat);
        fclose(fp);
        return 2;
    }
    for (uint32_t b = 0; b < N; b++) {
        owner[b] = -1;
        seen[b] = -1;
    }

    for (int i = 0; i < QFST_NUM_ENTRIES; i++) {
        if (!in_use[i])
            continue;

        const qfst_direntry *e = &dir[i];
        uint32_t n = e->file_size / B + (e->file_size % B != 0);
        if (n == 0) {
            if (e->starting_block != QFST_NO_BLOCK)
                report("CHAIN", "entry %d is empty but starts at block %u",
                       i, e->starting_block);
            continue;
        }

        uint32_t current = e->starting_block;
        for (uint32_t step = 0; step < n; step++) {
            if (!valid_block(current, N)) {
                report("CHAIN", "entry %d has invalid block %u at step %u",
                       i, current, step + 1);
                break;
            }
            if (fat[current] == QFST_FAT_FREE) {
                report("CHAIN", "entry %d uses free block %u", i, current);
                break;
            }
            if (seen[current] == i) {
                report("CHAIN", "entry %d loops at block %u", i, current);
                break;
            }
            seen[current] = i;

            if (owner[current] == -1)
                owner[current] = i;
            else if (owner[current] != i)
                report("CROSSLINK", "entries %d and %d both use block %u",
                       owner[current], i, current);

            uint32_t next = fat[current];
            if (step + 1 == n) {
                if (next != QFST_FAT_END)
                    report("CHAIN",
                           "entry %d's chain continues past its %u block(s)",
                           i, n);
                break;
            }
            if (next == QFST_FAT_END) {
                report("CHAIN", "entry %d's chain ends before block %u of %u",
                       i, step + 2, n);
                break;
            }
            current = next;
        }
    }

    uint32_t free_blocks = 0;
    uint32_t lost_blocks = 0;
    size_t lost_capacity = (size_t)N * 8 + 1;
    char *lost_list = malloc(lost_capacity);
    if (lost_list == NULL) {
        perror("malloc");
        free(seen);
        free(owner);
        free(fat);
        fclose(fp);
        return 2;
    }
    size_t lost_used = 0;
    for (uint32_t b = 1; b < N; b++) {
        if (fat[b] == QFST_FAT_FREE) {
            free_blocks++;
        } else if (owner[b] == -1) {
            int written = snprintf(lost_list + lost_used,
                                   lost_capacity - lost_used,
                                   "%s%u", lost_blocks ? ", " : "", b);
            if (written < 0 || (size_t)written >=
                               lost_capacity - lost_used) {
                fprintf(stderr, "Error: can't format lost block list\n");
                free(lost_list);
                free(seen);
                free(owner);
                free(fat);
                fclose(fp);
                return 2;
            }
            lost_used += (size_t)written;
            lost_blocks++;
        }
    }
    if (lost_blocks > 0)
        report("LOST", "%u block(s) are in use but belong to no file (%s)",
               lost_blocks, lost_list);
    free(lost_list);

    if (sb.available_blocks != free_blocks)
        report("COUNT", "available_blocks is %u, expected %u",
               sb.available_blocks, free_blocks);
    if (sb.available_direntries != free_entries)
        report("COUNT", "available_direntries is %u, expected %u",
               sb.available_direntries, free_entries);

    if (problems == 0)
        printf("No problems found\n");
    else
        printf("%d problem(s) found\n", problems);

    free(seen);
    free(owner);
    free(fat);
    fclose(fp);
    return problems ? 1 : 0;
}
