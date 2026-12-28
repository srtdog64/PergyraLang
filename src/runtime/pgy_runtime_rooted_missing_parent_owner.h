#ifndef PGY_RUNTIME_ROOTED_MISSING_PARENT_OWNER_H
#define PGY_RUNTIME_ROOTED_MISSING_PARENT_OWNER_H

/* This owner classifies a proved missing parent, never a path to open.
 * Call only after lexical policy, root normalization, and (on Windows)
 * the original reparse and prefix checks. A false fact fails closed. */
static inline bool
pgy_runtime_rooted_directory_ready(const char *root_real)
{
    if (root_real == NULL || root_real[0] == '\0')
        return false;
#ifdef _WIN32
    DWORD attrs = GetFileAttributesA(root_real);
    return attrs != INVALID_FILE_ATTRIBUTES
        && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0
        && (attrs & FILE_ATTRIBUTE_REPARSE_POINT) == 0
        && !pgy_runtime_path_has_reparse_component(root_real);
#else
    struct stat st;
    return stat(root_real, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

/* Walk only toward an existing ancestor. Every discarded component was
 * positively absent; a dangling link or inaccessible ancestor is not an
 * absence proof. Verify that existing ancestor against the same canonical
 * root boundary used by the resolver. No open follows. */
static inline bool
pgy_runtime_verified_root_missing_parent(const char *root_real,
                                        const char *parent)
{
    char *cursor;
    size_t parent_size;
    bool saw_missing = false;
    bool proven = false;
    if (parent == NULL || parent[0] == '\0'
        || !pgy_runtime_rooted_directory_ready(root_real))
        return false;
    parent_size = strlen(parent) + 1;
    cursor = (char *)malloc(parent_size);
    if (cursor == NULL)
        return false;
    memcpy(cursor, parent, parent_size);

    for (;;) {
#ifdef _WIN32
        DWORD attrs = GetFileAttributesA(cursor);
        if (attrs != INVALID_FILE_ATTRIBUTES) {
            if (saw_missing && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0
                && (attrs & FILE_ATTRIBUTE_REPARSE_POINT) == 0
                && !pgy_runtime_path_has_reparse_component(cursor)) {
                char *ancestor = pgy_runtime_normalize_full_path_dup(cursor);
                proven = ancestor != NULL
                    && pgy_runtime_prefix_match_path(root_real, ancestor);
                free(ancestor);
            }
            break;
        }
        DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
            break;
#else
        struct stat st;
        if (lstat(cursor, &st) == 0) {
            if (saw_missing && S_ISDIR(st.st_mode)) {
                char *ancestor = pgy_runtime_normalize_full_path_dup(cursor);
                proven = ancestor != NULL
                    && pgy_runtime_prefix_match_path(root_real, ancestor);
                free(ancestor);
            }
            break;
        }
        if (errno != ENOENT)
            break;
#endif
        saw_missing = true;
        char *next = pgy_runtime_path_dirname_dup(cursor);
        if (next == NULL || next[0] == '\0'
            || strlen(next) >= strlen(cursor)) {
            free(next);
            break;
        }
        free(cursor);
        cursor = next;
    }
    free(cursor);
    return proven;
}

#endif
