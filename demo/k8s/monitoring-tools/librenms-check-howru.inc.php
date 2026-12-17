<?php

$check_parser = static function (string $output, array $metrics): array {
    $result = [];
    foreach ($metrics as $name => $metric) {
        if ($name === '') {
            $name = $metric['full_name'] === '/' ? 'root' : 'ds_' . substr(hash('sha256', $metric['full_name']), 0, 12);
        }
        if (isset($result[$name])) {
            $name = 'ds_' . substr(hash('sha256', $metric['full_name']), 0, 12);
        }
        if (isset($result[$name])) {
            \Illuminate\Support\Facades\Log::warning('Almond service performance data has duplicate names.', ['name' => $metric['full_name']]);
            continue;
        }

        $value = $metric['value'];
        if ($metric['uom'] === 'B' && is_string($value) &&
            preg_match('/^([+-]?(?:\d+(?:\.\d*)?|\.\d+))([KMGTPE])i$/', $value, $matches)) {
            $value = (float) $matches[1] * (1024 ** (strpos('KMGTPE', $matches[2]) + 1));
        }
        if (!is_numeric($value) && $value !== 'U') {
            \Illuminate\Support\Facades\Log::warning('Almond service performance data has an invalid value.', ['name' => $metric['full_name'], 'value' => $value]);
            $value = 'U';
        }
        $metric['value'] = $value;
        $result[$name] = $metric;
    }

    return $result;
};
