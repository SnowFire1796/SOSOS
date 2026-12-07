#include "sosos/file_authorization.hpp"
#include <cassert>
#include <cstdint>

int main() {
    using sosos::service::filesystem::is_account_database_path;
    using sosos::service::filesystem::kCanonicalPathBytes;

    assert(is_account_database_path("/ACCOUNTS.DB", kCanonicalPathBytes));
    assert(is_account_database_path("//accounts.db", kCanonicalPathBytes));
    assert(is_account_database_path("////ACCOUNTS.DB", kCanonicalPathBytes));
    assert(is_account_database_path("/./ACCOUNTS.DB", kCanonicalPathBytes));
    assert(is_account_database_path("/tmp/../ACCOUNTS.DB", kCanonicalPathBytes));
    assert(is_account_database_path("/tmp/../../accounts.db", kCanonicalPathBytes));
    assert(!is_account_database_path("/ACCOUNTS.DBX", kCanonicalPathBytes));
    assert(!is_account_database_path("/ACCOUNTS.DB/OTHER", kCanonicalPathBytes));
    assert(!is_account_database_path("/OTHER/ACCOUNTS.DB", kCanonicalPathBytes));
    using sosos::service::filesystem::is_temporary_path;
    assert(is_temporary_path("/tmp/file.txt", kCanonicalPathBytes));
    assert(is_temporary_path("/tmp/subdir/file.txt", kCanonicalPathBytes));
    assert(is_temporary_path("/tmp/./file.txt", kCanonicalPathBytes));
    assert(!is_temporary_path("/tmp", kCanonicalPathBytes));
    assert(!is_temporary_path("/tmp/../ACCOUNTS.DB", kCanonicalPathBytes));
    assert(!is_temporary_path("/tmp/../../tmp/file.txt", kCanonicalPathBytes));
    assert(!is_temporary_path("/home/file.txt", kCanonicalPathBytes));
    assert(!is_temporary_path("tmp/file.txt", kCanonicalPathBytes));
    assert(!is_temporary_path("/TMP/file.txt", kCanonicalPathBytes));
    using sosos::service::filesystem::is_protected_system_path;
    assert(is_protected_system_path("/INIT.SOS", kCanonicalPathBytes));
    assert(is_protected_system_path("//console.sos", kCanonicalPathBytes));
    assert(is_protected_system_path("/tmp/../WINMGR.SOS", kCanonicalPathBytes));
    assert(is_protected_system_path("/FILESYS.SOS/", kCanonicalPathBytes));
    assert(is_protected_system_path("/WM1.JRN", kCanonicalPathBytes));
    assert(is_protected_system_path("/tmp/../wm4.jrn", kCanonicalPathBytes));
    assert(!is_protected_system_path("/USER.SOS", kCanonicalPathBytes));
    assert(!is_protected_system_path("/BACKUP/INIT.SOS", kCanonicalPathBytes));
    assert(!is_account_database_path("", kCanonicalPathBytes));
    assert(!is_account_database_path(nullptr, kCanonicalPathBytes));

    char separator_only[kCanonicalPathBytes]{};
    for (uint32_t i = 0U; i < kCanonicalPathBytes - 1U; ++i)
        separator_only[i] = '/';
    assert(!is_account_database_path(separator_only, kCanonicalPathBytes));

    char unterminated[kCanonicalPathBytes];
    for (char& value : unterminated) value = '/';
    assert(!is_account_database_path(unterminated, kCanonicalPathBytes));
    return 0;
}
