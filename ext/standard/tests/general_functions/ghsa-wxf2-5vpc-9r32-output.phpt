--TEST--
GHSA-8w5p-3fr7-83xp (ambiguous multibyte shell syntax is neutralized on every platform)
--SKIPIF--
<?php
/* Windows splits characters by the command decoder, not the C runtime locale.
 * See ghsa-wxf2-5vpc-9r32-win32.phpt. */
if (substr(PHP_OS, 0, 3) === 'WIN') die('skip not for Windows');
$locales = substr(PHP_OS, 0, 3) === 'WIN'
    ? ['.936', 'Chinese_China.936']
    : ['zh_CN.GBK', 'zh_CN.gbk'];
foreach ($locales as $locale) {
    if (setlocale(LC_CTYPE, $locale)) {
        return;
    }
}
die('skip GBK locale not available');
?>
--FILE--
<?php
$locales = substr(PHP_OS, 0, 3) === 'WIN'
    ? ['.936', 'Chinese_China.936']
    : ['zh_CN.GBK', 'zh_CN.gbk'];
foreach ($locales as $locale) {
    if (setlocale(LC_CTYPE, $locale)) {
        break;
    }
}

$cmdMetacharacters = ['|', '`', '\\', '^', '{', '}', '~', '%', '!', '"', "'"];
foreach ($cmdMetacharacters as $meta) {
    if (substr(PHP_OS, 0, 3) !== 'WIN' && ($meta === '%' || $meta === '!')) {
        echo bin2hex($meta), ": not shell syntax\n";
        continue;
    }
    $input = "\x81" . $meta;
    echo bin2hex($meta), ': ', escapeshellcmd($input) === $input ? 'RAW' : 'safe', "\n";
}

/* Some libc implementations accept the shell's quote delimiter as a trail byte. */
$delimiter = substr(PHP_OS, 0, 3) === 'WIN' ? '"' : "'";
$input = "\x81" . $delimiter;
echo 'arg delimiter: ', (strpos(escapeshellarg($input), $input) !== false) ? 'RAW' : 'safe', "\n";
foreach (['%', '!', '\\'] as $meta) {
    if (substr(PHP_OS, 0, 3) !== 'WIN') {
        echo 'arg ', bin2hex($meta), ": not shell syntax\n";
        continue;
    }
    $input = "\x81" . $meta;
    echo 'arg ', bin2hex($meta), ': ', (strpos(escapeshellarg($input), $input) !== false) ? 'RAW' : 'safe', "\n";
}
echo 'paired command delimiter: ', bin2hex(escapeshellcmd($delimiter . "\x81" . $delimiter)), "\n";

$legitimate = "\x81A\x81B\x81a\x81b";
echo 'legitimate: ', bin2hex(escapeshellcmd($legitimate)), "\n";
?>
--EXPECTREGEX--
7c: safe
60: safe
5c: safe
5e: safe
7b: safe
7d: safe
7e: safe
25: (safe|not shell syntax)
21: (safe|not shell syntax)
22: safe
27: safe
arg delimiter: safe
arg 25: (safe|not shell syntax)
arg 21: (safe|not shell syntax)
arg 5c: (safe|not shell syntax)
paired command delimiter: (2727|5c27|5e225e22|5e22)
legitimate: 8141814281618162
