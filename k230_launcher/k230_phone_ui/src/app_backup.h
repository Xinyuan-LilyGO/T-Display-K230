#ifndef K230_APP_BACKUP_H
#define K230_APP_BACKUP_H
/* Portable versioned archive of application settings, credentials and ROMs.
 * root is normally /root; an isolated root supports recovery validation. */
int app_backup_export(const char *root, const char *archive);
int app_backup_import(const char *root, const char *archive);
#endif
