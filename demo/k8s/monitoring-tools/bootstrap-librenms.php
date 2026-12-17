<?php

require '/opt/librenms/vendor/autoload.php';
$app = require '/opt/librenms/bootstrap/app.php';
$app->make(\Illuminate\Contracts\Console\Kernel::class)->bootstrap();

$password = file_get_contents('/opt/almond/admin/password');
$user = \App\Models\User::where('username', 'almond-admin')->first();
if (!$user) {
    if (\App\Models\User::exists()) {
        fwrite(STDERR, "LibreNMS already has users; refusing to add a demo administrator.\n");
        exit(1);
    }
    ob_start();
    $status = \Illuminate\Support\Facades\Artisan::call('user:add', [
        'username' => 'almond-admin',
        '--password' => $password,
        '--role' => ['admin'],
        '--no-interaction' => true,
    ]);
    $output = ob_get_clean();
    if ($status !== 0) {
        fwrite(STDERR, $output . \Illuminate\Support\Facades\Artisan::output());
        exit($status);
    }
    $user = \App\Models\User::where('username', 'almond-admin')->firstOrFail();
}
if (!$user->hasRole('admin') || !\Illuminate\Support\Facades\Hash::check($password, $user->password)) {
    fwrite(STDERR, "LibreNMS administrator does not match the bootstrap credentials; refusing to replace it.\n");
    exit(1);
}
$user->tokens()->where('name', 'almond-integration')->delete();
echo $user->createToken('almond-integration')->plainTextToken;
