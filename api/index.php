<?php
// Entrypoint Serverless Function Vercel untuk Absensi Siswa & PKL
// SMK NU Wargabinangun
error_reporting(E_ALL & ~E_DEPRECATED & ~E_USER_DEPRECATED & ~E_NOTICE);
@ini_set('display_errors', '0');
@ini_set('display_startup_errors', '0');
@ini_set('log_errors', '1');

// 1. Bersihkan parameter url jika berisi index.php atau prefix subfolder localhost
if (isset($_GET['url'])) {
    $cleanUrl = trim($_GET['url'], '/');
    $cleanUrl = preg_replace('#^(AbsensiRFID/web/public/|AbsensiRFID/web/|AbsensiRFID/|web/public/|public/)#i', '', $cleanUrl);
    if ($cleanUrl === '' || $cleanUrl === 'index.php' || $cleanUrl === 'api/index.php') {
        unset($_GET['url']);
    } else {
        $_GET['url'] = $cleanUrl;
    }
}

$requestUri = $_SERVER['REQUEST_URI'] ?? '/';
$parsedPath = parse_url($requestUri, PHP_URL_PATH) ?? '/';

// 2. Tangani direct call ke endpoint API jika dipanggil
if (strpos($parsedPath, '/web/public/api/') === 0 || (strpos($parsedPath, '/api/') === 0 && $parsedPath !== '/api/index.php')) {
    $script = preg_replace('#^/(web/public/api|api)/#', '', $parsedPath);
    $apiFile = __DIR__ . '/../web/public/api/' . $script;
    if (file_exists($apiFile) && is_file($apiFile)) {
        require $apiFile;
        exit;
    }
}

// 3. Tangani file statis (assets, uploads, favicon, manifest, sw.js) jika diteruskan Vercel ke runtime
$urlParam = $_GET['url'] ?? '';
$candidate = $urlParam ?: ltrim($parsedPath, '/');
$candidate = preg_replace('#^web/public/#', '', $candidate);

if (preg_match('#^(assets/|uploads/|favicon\.ico|manifest\.json|sw\.js|offline\.html)#', $candidate)) {
    $filePath = realpath(__DIR__ . '/../web/public/' . $candidate);
    $pubDir   = realpath(__DIR__ . '/../web/public');
    if ($filePath && $pubDir && strpos($filePath, $pubDir) === 0 && is_file($filePath)) {
        $ext = strtolower(pathinfo($filePath, PATHINFO_EXTENSION));
        $mimeTypes = [
            'css'   => 'text/css; charset=UTF-8',
            'js'    => 'application/javascript; charset=UTF-8',
            'json'  => 'application/json; charset=UTF-8',
            'png'   => 'image/png',
            'jpg'   => 'image/jpeg',
            'jpeg'  => 'image/jpeg',
            'gif'   => 'image/gif',
            'svg'   => 'image/svg+xml',
            'ico'   => 'image/x-icon',
            'woff'  => 'font/woff',
            'woff2' => 'font/woff2',
            'ttf'   => 'font/ttf',
            'eot'   => 'application/vnd.ms-fontobject',
            'webp'  => 'image/webp'
        ];
        $contentType = $mimeTypes[$ext] ?? 'application/octet-stream';
        header("Content-Type: {$contentType}");
        header("Cache-Control: public, max-age=31536000, immutable");
        if (in_array($ext, ['css', 'js', 'json', 'svg', 'html']) && extension_loaded('zlib') && !ob_get_level()) {
            ob_start('ob_gzhandler');
        } else {
            header("Content-Length: " . filesize($filePath));
        }
        readfile($filePath);
        if (ob_get_level()) {
            ob_end_flush();
        }
        exit;
    }
}

// 4. Set working directory ke web/public
chdir(__DIR__ . '/../web/public');

// 5. Muat inisialisasi aplikasi MVC
require_once __DIR__ . '/../web/app/init.php';

// 6. Jalankan controller & method MVC (Output HTML langsung ke browser, no download)
$app = new App();
