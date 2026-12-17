<?php

namespace Illuminate\Support\Facades {
    class Log
    {
        public static array $warnings = [];

        public static function warning(string $message, array $context): void
        {
            self::$warnings[] = [$message, $context];
        }
    }
}

namespace {
    require $argv[1];

    $result = $check_parser('', [
        '' => ['value' => '79066Mi', 'uom' => 'B', 'full_name' => '/'],
        'time' => ['value' => '0.5', 'uom' => 's', 'full_name' => 'time'],
        'bad' => ['value' => 'not-a-number', 'uom' => '', 'full_name' => 'bad'],
        'unknown' => ['value' => 'U', 'uom' => '', 'full_name' => 'unknown'],
    ]);

    if (($result['root']['value'] ?? null) !== 79066.0 * 1024 * 1024 ||
        ($result['time']['value'] ?? null) !== '0.5' ||
        ($result['unknown']['value'] ?? null) !== 'U' ||
        ($result['bad']['value'] ?? null) !== 'U' || count(\Illuminate\Support\Facades\Log::$warnings) !== 1) {
        fwrite(STDERR, "LibreNMS performance parser test failed.\n");
        exit(1);
    }
    echo "LibreNMS performance parser test passed.\n";
}
