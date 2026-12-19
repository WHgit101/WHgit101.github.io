/* pattern.c - 의심 이름 패턴 판정 (FEAT-09) */
#include "filedefencer.h"
#include <strings.h>

static const char *const susp_ext[] = {"locked", "lock", "encrypted", "enc", "crypt", "crypted", "ransom", NULL};
/* 편집기·다운로더가 만드는 정상적인 덧붙임 */
static const char *const benign_ext[] = {"swp", "swx", "tmp", "bak", "part", "crdownload", "orig", NULL};
static const char *const note_words[] = {"decrypt", "ransom", "recover_files", "restore_files", "how_to_recover", NULL};
static const char *const note_ext[] = {"txt", "html", "hta", NULL};

static const char *ext_of(const char *base)
{
    const char *dot = strrchr(base, '.');
    return (dot && dot != base) ? dot + 1 : NULL;
}

static int in_list(const char *s, const char *const *list)
{
    int i;
    for (i = 0; list[i]; i++)
        if (strcasecmp(s, list[i]) == 0)
            return 1;
    return 0;
}

int rename_is_suspicious(const char *old_path, const char *new_path)
{
    const char *ob, *nb, *ne;
    size_t ol, nl;
    if (!old_path || !new_path)
        return 0;
    ob = path_basename(old_path);
    nb = path_basename(new_path);
    nl = strlen(nb);
    if (nl > 0 && nb[nl - 1] == '~') /* 편집기 백업 */
        return 0;
    ne = ext_of(nb);
    if (ne && in_list(ne, benign_ext))
        return 0;
    if (ne && in_list(ne, susp_ext))
        return 1;
    ol = strlen(ob);
    /* 기존 이름 뒤에 확장자가 덧붙은 경우 (a.pdf -> a.pdf.xxx) */
    if (nl > ol + 1 && strncmp(nb, ob, ol) == 0 && nb[ol] == '.')
        return 1;
    return 0;
}

int name_is_ransom_note(const char *path)
{
    const char *base, *ext;
    int i;
    if (!path)
        return 0;
    base = path_basename(path);
    ext = ext_of(base);
    if (!ext || !in_list(ext, note_ext))
        return 0;
    for (i = 0; note_words[i]; i++)
        if (strcasestr(base, note_words[i]))
            return 1;
    return 0;
}
