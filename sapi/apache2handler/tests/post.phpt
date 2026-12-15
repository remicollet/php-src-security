--TEST--
Apache: POST request body
--SKIPIF--
<?php include "skipif.inc"; ?>
--FILE--
<?php

require_once "tester.inc";

$code = <<<EOT
<?php
echo \$_POST['name'], ' ', file_get_contents('php://input'), "\n";
EOT;

$headers = ['Content-Type' => 'application/x-www-form-urlencoded'];

$tester = new Apache2Handler\Tester('', $code);
$tester->start();
$tester->expectLogStartNotices();
$tester->request('', $headers, null, null, 'name=length')
    ->expectBody('length name=length');
$tester->request(
    '',
    $headers + ['Transfer-Encoding' => 'chunked'],
    null,
    null,
    "5\r\nname=\r\n7\r\nchunked\r\n0\r\n\r\n"
)->expectBody('chunked name=chunked');
$tester->terminate();
$tester->expectLogTerminatingNotices();
$tester->close();

?>
Done
--EXPECT--
Done
--CLEAN--
<?php
require_once "tester.inc";
Apache2Handler\Tester::clean();
?>
