--TEST--
GHSA-588p-2r25-9crr (Heap over-reads in mysqlnd packet parsers - greet packet second scramble part over-read)
--SKIPIF--
<?php
if (!extension_loaded('mysqli')) die('skip mysqli extension not available');
?>
--INI--
mysqlnd.net_cmd_buffer_size=4096
--FILE--
<?php
require_once 'fake_server.inc';

$port = 33305;
$process = run_fake_server_in_background('greet_scramble_over_read', $port);
$process->wait();

try {
    $conn = new mysqli("127.0.0.1", "root", "", "", $port);
} catch (mysqli_sql_exception $e) {
    echo $e->getMessage(), PHP_EOL;
}

$process->terminate();

print "done!";
?>
--EXPECTF--
[*] Server started
[*] Connection established
[*] Sending - Malicious Greeting [scramble past the packet]: 2048 bytes

Warning: mysqli::__construct(): Premature end of data (mysqlnd_wireprotocol.c:%d) in %s on line %d

Warning: mysqli::__construct(): GREET packet shorter than expected in %s on line %d

Warning: mysqli::__construct(): Error while reading greeting packet. PID=%d in %s on line %d

Warning: mysqli::__construct(): [2002]  (trying to connect via (null)) in %s

Warning: mysqli::__construct(): (HY000/2002):  in %s
done!
