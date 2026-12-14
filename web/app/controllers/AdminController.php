<?php
class AdminController extends Controller {
    private $laporanModel;

    public function __construct() {
        AuthHelper::checkRole(['admin']);
        $this->laporanModel = $this->model('Laporan');
    }

    public function laporan() {
        $tab = $_GET['tab'] ?? 'guru'; // 'guru' or 'siswa'

        $filters = [
            'dari' => $_GET['dari'] ?? '',
            'sampai' => $_GET['sampai'] ?? '',
            'status' => $_GET['status'] ?? '',
            'search' => $_GET['search'] ?? '',
        ];

        // Pagination
        $page = isset($_GET['page']) ? (int)$_GET['page'] : 1;
        $limit = 15;
        $offset = ($page - 1) * $limit;
        $filters['limit'] = $limit;
        $filters['offset'] = $offset;

        if ($tab === 'guru') {
            $dataAbsensi = $this->laporanModel->getRekapGuru($filters);
            $totalData = $this->laporanModel->countRekapGuru($filters);
            $stats = $this->laporanModel->getStatsRekapGuru($filters);
            
            $totalDays = ($stats['hadir'] + $stats['terlambat'] + $stats['izin'] + $stats['sakit'] + $stats['alfa']) ?: 1;
            $stats['persentase'] = round((($stats['hadir'] + $stats['terlambat']) / $totalDays) * 100, 2);

        } else {
            $filters['jurusan'] = $_GET['jurusan'] ?? '';
            $filters['tingkat'] = $_GET['tingkat'] ?? '';
            
            $dataAbsensi = $this->laporanModel->getRekapSiswa($filters);
            $totalData = $this->laporanModel->countRekapSiswa($filters);
            $stats = $this->laporanModel->getStatsRekapSiswa($filters);
            
            $totalDays = ($stats['hadir'] + $stats['terlambat'] + $stats['izin'] + $stats['sakit'] + $stats['alfa']) ?: 1;
            $stats['persentase'] = round((($stats['hadir'] + $stats['terlambat']) / $totalDays) * 100, 2);
        }

        $totalPages = ceil($totalData / $limit);

        $data = [
            'judul' => 'Laporan Absensi (Admin)',
            'tab' => $tab,
            'filters' => $filters,
            'dataAbsensi' => $dataAbsensi,
            'stats' => $stats,
            'page' => $page,
            'totalPages' => $totalPages,
            'totalData' => $totalData
        ];

        $this->view('templates/header', $data);
        $this->view('laporan/admin', $data);
        $this->view('templates/footer');
    }

    public function generateAlfa() {
        AuthHelper::checkRole(['admin']);
        
        $absensiModel = $this->model('Absensi');
        $resSiswa = $absensiModel->generateAlfaSiswaHariIni();
        $resGuru  = $absensiModel->generateAlfaGuruHariIni();
        
        $totalAlfa = ($resSiswa['total_alfa'] ?? 0) + ($resGuru['total_alfa'] ?? 0);
        $totalIzin = ($resSiswa['total_izin'] ?? 0) + ($resGuru['total_izin'] ?? 0);
        
        $parts = [];
        if (!empty($resSiswa['message'])) $parts[] = $resSiswa['message'];
        if (!empty($resGuru['message']))  $parts[] = $resGuru['message'];
        $msg = implode(' &bull; ', $parts);
        
        if ($totalAlfa > 0 || $totalIzin > 0) {
            Flasher::setFlash($msg, 'Sukses', 'success');
        } else {
            Flasher::setFlash($msg ?: 'Semua siswa dan guru yang terjadwal sudah memiliki catatan presensi hari ini.', 'Pemberitahuan', 'info');
        }
        
        header('Location: ' . BASEURL . '/dashboard/admin');
        exit;
    }

    public function ai_config() {
        AuthHelper::checkRole(['admin']);
        header('Location: ' . BASEURL . '/dashboard/admin#ai-config');
        exit;
    }

    private function isCloudHosting(): bool {
        if (isset($_SERVER['VERCEL']) || isset($_ENV['VERCEL']) || !empty($_SERVER['HTTP_X_VERCEL_ID'])) {
            return true;
        }
        $httpHost = strtolower(explode(':', $_SERVER['HTTP_HOST'] ?? '')[0]);
        if (!empty($httpHost) && !in_array($httpHost, ['localhost', '127.0.0.1', '::1'], true) && filter_var($httpHost, FILTER_VALIDATE_IP) === false) {
            return true;
        }
        return false;
    }

    private function isPrivateLanIp(string $ip): bool {
        $hostOnly = explode(':', $ip)[0];
        if (!filter_var($hostOnly, FILTER_VALIDATE_IP)) {
            return false;
        }
        return filter_var($hostOnly, FILTER_VALIDATE_IP, FILTER_FLAG_NO_PRIV_RANGE | FILTER_FLAG_NO_RES_RANGE) === false;
    }

    // ─────────────────────────────────────────────────────────────────────────
    // KONFIGURASI IOT & ESP (TAMPILAN MENU PENUH, BUKAN POPUP)
    // ─────────────────────────────────────────────────────────────────────────
    public function iot() {
        AuthHelper::checkRole(['admin']);
        $iotModel = $this->model('IotDevice');
        $devices = $iotModel->getAllDevices();

        $baseClean = preg_replace('#/(AbsensiRFID|web|public).*#i', '', rtrim(BASEURL, '/'));
        $baseHostOnly = strtolower((string)(parse_url($baseClean, PHP_URL_HOST) ?? ''));
        $isLocalLoopback = in_array($baseHostOnly, ['localhost', '127.0.0.1', '::1', ''], true);

        if (!$isLocalLoopback) {
            // Gunakan host URL aktif ketika diakses dari domain hosting (misal https://www.absensmknu.web.id) atau IP LAN
            $serverHost = $baseClean;
            $serverIp   = $baseHostOnly;
            $serverPort = (string)(parse_url($baseClean, PHP_URL_PORT) ?: (str_starts_with($baseClean, 'https://') ? '443' : '80'));
        } else {
            // Cari IP lokal server komputer (bukan 127.0.0.1 agar dapat dijangkau ESP fisik)
            $serverIp = gethostbyname(gethostname());
            if (!$serverIp || $serverIp === '127.0.0.1') {
                $serverIp = $_SERVER['SERVER_ADDR'] ?? '192.168.1.100';
                if ($serverIp === '127.0.0.1' || $serverIp === '::1') {
                    $serverIp = '192.168.1.100';
                }
            }

            $serverPort = $_SERVER['SERVER_PORT'] ?? '80';
            $portSuffix = ($serverPort !== '80' && $serverPort !== '443') ? ":{$serverPort}" : '';
            $serverHost = "http://{$serverIp}{$portSuffix}";
        }

        // Tentukan perangkat yang aktif dipilih
        $selectedId = isset($_GET['device_id']) ? (int)$_GET['device_id'] : 0;
        $selectedDevice = null;
        if ($selectedId && !empty($devices)) {
            foreach ($devices as $d) {
                if ((int)$d->id === $selectedId) {
                    $selectedDevice = $d;
                    break;
                }
            }
        }
        if (!$selectedDevice && !empty($devices)) {
            $selectedDevice = $devices[0];
        }

        $data = [
            'judul'             => 'Konfigurasi IoT (ESP RFID)',
            'devices'           => $devices,
            'selectedDevice'    => $selectedDevice,
            'serverIp'          => $serverIp,
            'serverPort'        => $serverPort,
            'serverHost'        => $serverHost,
            'baseUrl'           => BASEURL,
            'fullApiEndpoint'   => rtrim(BASEURL, '/') . '/api/iot/attendance/student',
            'heartbeatEndpoint' => rtrim(BASEURL, '/') . '/api/iot/heartbeat'
        ];

        $this->view('templates/header', $data);
        $this->view('admin/iot', $data);
        $this->view('templates/footer');
    }

    public function iot_ping() {
        AuthHelper::checkRole(['admin']);
        header('Content-Type: application/json');

        $ip = trim($_POST['ip'] ?? '');
        $deviceId = (int)($_POST['device_id'] ?? 0);

        if (empty($ip)) {
            echo json_encode(['success' => false, 'message' => 'Alamat IP wajib diisi']);
            exit;
        }

        $cleanIp = preg_replace('#^https?://#', '', $ip);
        $cleanIp = rtrim($cleanIp, '/');

        $startTime = microtime(true);
        $iotModel = $this->model('IotDevice');
        $expectedHost = preg_replace('#/(AbsensiRFID|web|public).*#i', '', rtrim(BASEURL, '/'));

        // Jika web berjalan di Cloud Hosting (Vercel) dan target IP ESP adalah IP LAN Private (192.168.x.x / 10.x.x.x),
        // server cloud tidak dapat melakukan cURL ke jaringan lokal sekolah -> verifikasi via Cloud Heartbeat HTTPS dari ESP!
        if ($this->isCloudHosting() && ($cleanIp === '' || $cleanIp === '-' || strtolower($cleanIp) === 'localhost' || $this->isPrivateLanIp($cleanIp))) {
            $device = $deviceId > 0 ? $iotModel->getDeviceById($deviceId) : null;
            if (!$device) {
                $device = $iotModel->getDeviceByIp($cleanIp);
            }
            if (!$device) {
                $allDevices = $iotModel->getAllDevices();
                $device = !empty($allDevices) ? $allDevices[0] : null;
            }

            $latency = round((microtime(true) - $startTime) * 1000);
            $secsAgo = ($device && isset($device->seconds_ago) && $device->seconds_ago !== null)
                ? max(0, (int)$device->seconds_ago)
                : null;

            if ($device && $secsAgo !== null && $secsAgo <= 90) {
                $reportedIp = (!empty($device->ip_address) && $device->ip_address !== '-') ? $device->ip_address : $cleanIp;
                AppSetting::set('iot_ping_ack_' . $device->id, (string)time(), 'Konfirmasi ping ke LCD ESP via Cloud Heartbeat');
                echo json_encode([
                    'success'     => true,
                    'status'      => 'connected',
                    'via'         => 'cloud_heartbeat',
                    'seconds_ago' => $secsAgo,
                    'message'     => "ESP Terhubung ke Cloud (Heartbeat HTTPS aktif {$secsAgo} detik lalu, IP: {$reportedIp})",
                    'latency'     => $latency,
                    'ip'          => $reportedIp,
                    'esp_data'    => [
                        'mode'        => 'client',
                        'status'      => 'connected',
                        'app_mode'    => $device->app_mode ?? 'absen',
                        'wifi_ssid'   => $device->wifi_ssid ?? '',
                        'ip'          => $reportedIp,
                        'last_seen'   => $device->last_seen ?? '',
                        'server_host' => $expectedHost
                    ]
                ]);
            } else {
                $lastSeenLabel = ($device && !empty($device->last_seen)) ? ($device->last_seen . ' WIB') : 'Belum pernah terhubung ke cloud';
                $agoLabel = '';
                if ($secsAgo !== null) {
                    if ($secsAgo < 60) {
                        $agoLabel = " ({$secsAgo} detik lalu)";
                    } elseif ($secsAgo < 3600) {
                        $agoLabel = " (" . floor($secsAgo / 60) . " menit lalu)";
                    } else {
                        $agoLabel = " (" . floor($secsAgo / 3600) . " jam lalu)";
                    }
                }
                echo json_encode([
                    'success'  => false,
                    'status'   => 'disconnected',
                    'via'      => 'cloud_heartbeat',
                    'message'  => "Website aktif di Cloud ({$expectedHost}), tidak bisa ping langsung ke IP lokal {$cleanIp}. Belum ada Heartbeat HTTPS baru dalam 90 detik terakhir (Terakhir: {$lastSeenLabel}{$agoLabel}). Pastikan ESP menyala, terhubung WiFi, dan tidak gagal boot (misal pin D8/power DFPlayer).",
                    'latency'  => $latency,
                    'ip'       => $cleanIp
                ]);
            }
            exit;
        }

        $targetUrl = "http://{$cleanIp}/ping";
        
        $ch = curl_init($targetUrl);
        curl_setopt($ch, CURLOPT_RETURNTRANSFER, true);
        curl_setopt($ch, CURLOPT_CONNECTTIMEOUT_MS, 4500);
        curl_setopt($ch, CURLOPT_TIMEOUT_MS, 5000);
        $response = curl_exec($ch);
        $httpCode = curl_getinfo($ch, CURLINFO_HTTP_CODE);
        $curlError = curl_error($ch);
        curl_close($ch);

        $latency = round((microtime(true) - $startTime) * 1000);

        if ($httpCode === 200 && $response) {
            $espData = json_decode($response, true);
            $ssid = $espData['wifi_ssid'] ?? null;
            if ($deviceId > 0) {
                $iotModel->updateHeartbeatWithNetwork($deviceId, $cleanIp, $ssid);
            }
            echo json_encode([
                'success' => true,
                'status'  => 'connected',
                'via'     => 'direct_lan',
                'message' => 'Perangkat ESP Merespon (Connected)',
                'latency' => $latency,
                'ip'      => $cleanIp,
                'esp_data'=> $espData
            ]);
        } else {
            // Coba tes socket TCP port 80 jika endpoint /ping belum di-flash ke firmware
            $socket = @fsockopen($cleanIp, 80, $errno, $errstr, 2.5);
            if ($socket) {
                fclose($socket);
                if ($deviceId > 0) {
                    $iotModel->updateHeartbeatWithNetwork($deviceId, $cleanIp);
                }
                echo json_encode([
                    'success' => true,
                    'status'  => 'connected',
                    'via'     => 'direct_lan',
                    'message' => 'Perangkat ESP Online di Port 80 (Connected)',
                    'latency' => $latency,
                    'ip'      => $cleanIp,
                    'esp_data'=> ['mode' => 'client', 'status' => 'connected']
                ]);
            } else {
                echo json_encode([
                    'success' => false,
                    'status'  => 'disconnected',
                    'via'     => 'direct_lan',
                    'message' => 'Perangkat tidak merespon (Disconnected: ' . ($curlError ?: 'Request Timeout') . ')',
                    'latency' => $latency,
                    'ip'      => $cleanIp
                ]);
            }
        }
        exit;
    }

    public function iot_save_ip() {
        AuthHelper::checkRole(['admin']);
        header('Content-Type: application/json');

        $id = (int)($_POST['id'] ?? 1);
        $ip = trim($_POST['ip'] ?? '');

        if (empty($ip)) {
            echo json_encode(['success' => false, 'message' => 'Alamat IP tidak boleh kosong']);
            exit;
        }

        $cleanIp = preg_replace('#^https?://#', '', $ip);
        $cleanIp = rtrim($cleanIp, '/');

        $iotModel = $this->model('IotDevice');
        $device = $iotModel->getDeviceById($id);
        if (!$device) {
            $device = $iotModel->getByDeviceCode('ESP32_RFID_001');
            if ($device) $id = $device->id;
        }

        $iotModel->updateHeartbeatWithNetwork($id, $cleanIp);

        echo json_encode([
            'success' => true,
            'message' => "Alamat IP {$cleanIp} berhasil disimpan ke sistem",
            'ip'      => $cleanIp
        ]);
        exit;
    }

    public function iot_switch_mode() {
        AuthHelper::checkRole(['admin']);
        header('Content-Type: application/json');

        $ip = trim($_POST['ip'] ?? '');
        $deviceId = (int)($_POST['device_id'] ?? 0);
        $mode = strtolower(trim($_POST['mode'] ?? 'client'));
        if (!in_array($mode, ['ap', 'client'], true)) {
            $mode = 'client';
        }

        $cleanIp = preg_replace('#^https?://#', '', $ip);
        $cleanIp = rtrim($cleanIp, '/');

        $iotModel = $this->model('IotDevice');
        $device = $deviceId > 0 ? $iotModel->getDeviceById($deviceId) : null;
        if (!$device && !empty($cleanIp)) {
            $device = $iotModel->getDeviceByIp($cleanIp);
        }
        if (!$device) {
            $allDevs = $iotModel->getAllDevices();
            $device = !empty($allDevs) ? $allDevs[0] : null;
        }
        $resolvedId = $device ? (int)$device->id : ($deviceId > 0 ? $deviceId : 1);

        // Jika web berada di jaringan LAN yang sama (bukan Cloud Hosting), coba push langsung ke IP ESP terlebih dahulu
        $directSuccess = false;
        if (!empty($cleanIp) && filter_var($cleanIp, FILTER_VALIDATE_IP) && !($this->isCloudHosting() && $this->isPrivateLanIp($cleanIp))) {
            $targetUrl = "http://{$cleanIp}/switch_mode?mode={$mode}";
            $ch = curl_init($targetUrl);
            curl_setopt($ch, CURLOPT_RETURNTRANSFER, true);
            curl_setopt($ch, CURLOPT_CONNECTTIMEOUT_MS, 2000);
            curl_setopt($ch, CURLOPT_TIMEOUT_MS, 3000);
            $response = curl_exec($ch);
            $httpCode = curl_getinfo($ch, CURLINFO_HTTP_CODE);
            curl_close($ch);
            if ($httpCode === 200) {
                $directSuccess = true;
            }
        }

        if ($directSuccess) {
            AppSetting::set('iot_cmd_mode_' . $resolvedId, '');
            echo json_encode([
                'success' => true,
                'via'     => 'direct_lan',
                'message' => ($mode === 'ap')
                    ? "Mode Access Point (AP+STA) berhasil diaktifkan pada {$cleanIp} TANPA memutus koneksi WiFi ESP!"
                    : "ESP {$cleanIp} berhasil dikembalikan ke Mode Client murni.",
                'mode'    => $mode
            ]);
            exit;
        }

        // Antrekan perintah lewat Cloud Heartbeat agar ESP otomatis membuka/menutup AP+STA saat heartbeat berikutnya (<= 10 detik) tanpa logout WiFi!
        AppSetting::set('iot_cmd_mode_' . $resolvedId, $mode . '|' . time(), 'Perintah remote ganti mode jaringan ESP (AP+STA / Client)');
        $iotModel->logActivity($resolvedId, 'Antrean Cloud Switch Mode: ' . strtoupper($mode), 200);

        echo json_encode([
            'success' => true,
            'via'     => 'cloud_queue',
            'message' => ($mode === 'ap')
                ? "Perintah Mode Access Point (AP+STA) dikirim ke antrean Cloud. Hotspot 'ESP-ABSENSI-RFID' (192.168.4.1) aktif otomatis dalam <= 10 detik pada heartbeat berikutnya TANPA memutus WiFi ESP!"
                : "Perintah tutup Hotspot AP dikirim ke antrean Cloud. ESP tetap terhubung ke WiFi dalam Mode Client (<= 10 detik).",
            'mode'    => $mode
        ]);
        exit;
    }

    public function iot_save_config() {
        AuthHelper::checkRole(['admin']);
        header('Content-Type: application/json');

        $id = (int)($_POST['id'] ?? 1);
        $ip = trim($_POST['ip'] ?? '');
        $ssid = trim($_POST['ssid'] ?? '');
        $pass = trim($_POST['pass'] ?? '');
        $host = trim($_POST['host'] ?? '');

        // Normalisasi host ESP: domain cloud otomatis https://, IP LAN/localhost otomatis http://
        if (!empty($host)) {
            $host = preg_replace('#/(AbsensiRFID|web|public).*#i', '', $host);
            if (!str_starts_with($host, 'http://') && !str_starts_with($host, 'https://')) {
                $rawHostOnly = strtolower(explode(':', explode('/', $host)[0])[0]);
                $isLocalHost = in_array($rawHostOnly, ['localhost', '127.0.0.1'], true)
                    || str_ends_with($rawHostOnly, '.local')
                    || filter_var($rawHostOnly, FILTER_VALIDATE_IP) !== false;
                $host = ($isLocalHost ? 'http://' : 'https://') . $host;
            }
            $host = rtrim($host, '/');
        }

        $cleanIp = preg_replace('#^https?://#', '', $ip);
        $cleanIp = rtrim($cleanIp, '/');

        $iotModel = $this->model('IotDevice');
        $currentDev = $iotModel->getDeviceById($id);
        if (!$currentDev) {
            $currentDev = $iotModel->getByDeviceCode('ESP32_RFID_001');
            if ($currentDev) $id = $currentDev->id;
        }

        if (empty($ssid) && $currentDev && !empty($currentDev->wifi_ssid)) {
            $ssid = $currentDev->wifi_ssid;
        }

        $deviceName = !empty($_POST['device_name']) ? trim($_POST['device_name']) : ($currentDev->device_name ?? 'RFID Scanner');
        $location   = !empty($_POST['location']) ? trim($_POST['location']) : ($currentDev->location ?? 'Gerbang Utama');
        $status     = in_array($_POST['status'] ?? '', ['active', 'inactive']) ? $_POST['status'] : ($currentDev->status ?? 'active');

        $dataUpdate = [
            'device_name' => $deviceName,
            'location'    => $location,
            'status'      => $status,
            'pending_ssid'=> $ssid,
            'pending_host'=> $host
        ];
        if (!empty($pass)) {
            $dataUpdate['pending_pass'] = $pass;
        }

        $iotModel->updateDeviceDetails($id, $dataUpdate);
        AppSetting::set('iot_cmd_mode_' . $id, '');

        $directSuccess = false;
        if (!empty($cleanIp) && filter_var($cleanIp, FILTER_VALIDATE_IP) && !($this->isCloudHosting() && $this->isPrivateLanIp($cleanIp))) {
            $ch = curl_init("http://{$cleanIp}/save");
            curl_setopt($ch, CURLOPT_POST, true);
            curl_setopt($ch, CURLOPT_POSTFIELDS, http_build_query([
                'ssid' => $ssid,
                'pass' => $pass,
                'host' => $host
            ]));
            curl_setopt($ch, CURLOPT_RETURNTRANSFER, true);
            curl_setopt($ch, CURLOPT_CONNECTTIMEOUT_MS, 2000);
            curl_setopt($ch, CURLOPT_TIMEOUT_MS, 3000);
            $res = curl_exec($ch);
            $code = curl_getinfo($ch, CURLINFO_HTTP_CODE);
            curl_close($ch);
            if ($code === 200) {
                $directSuccess = true;
                $iotModel->clearPendingConfig($id);
                $iotModel->logActivity($id, "Direct Push Sukses: Mengirim config baru ke {$cleanIp}", 200);
            }
        }

        echo json_encode([
            'success'     => true,
            'direct_push' => $directSuccess,
            'message'     => $directSuccess 
                ? 'Konfigurasi langsung diterima & di-ACC oleh ESP! Alat sedang restart ke jaringan baru.' 
                : 'Konfigurasi disimpan. ESP akan otomatis merespon & menerapkan konfigurasi saat heartbeat berikutnya (maks 10 detik).'
        ]);
        exit;
    }

    public function iot_cancel_pending() {
        AuthHelper::checkRole(['admin']);
        header('Content-Type: application/json');

        $id = (int)($_POST['id'] ?? 1);
        $iotModel = $this->model('IotDevice');
        $res = $iotModel->clearPendingConfig($id);

        echo json_encode([
            'success' => (bool)$res,
            'message' => $res ? 'Antrean sinkronisasi pending berhasil dibatalkan.' : 'Gagal membatalkan antrean pending.'
        ]);
        exit;
    }

    public function iot_get_status() {
        AuthHelper::checkRole(['admin']);
        header('Content-Type: application/json');

        $id = (int)($_GET['id'] ?? 0);
        $iotModel = $this->model('IotDevice');
        $device = $id > 0 ? $iotModel->getDeviceById($id) : null;
        if (!$device) {
            $devices = $iotModel->getAllDevices();
            $device = !empty($devices) ? $devices[0] : null;
        }
        if ($device) {
            $device->net_mode = AppSetting::get('iot_net_mode_' . $device->id, 'client');
        }

        echo json_encode([
            'success' => true,
            'device'  => $device
        ]);
        exit;
    }

    // ─────────────────────────────────────────────────────────────────────────
    // PROXY / ALIAS UNTUK FITUR WHATSAPP ADMIN
    // ─────────────────────────────────────────────────────────────────────────
    public function wa_notif_masuk() {
        header('Location: ' . BASEURL . '/wa');
        exit;
    }

    public function wa_notif_pulang() {
        header('Location: ' . BASEURL . '/wa');
        exit;
    }

    public function wa_config() {
        header('Location: ' . BASEURL . '/wa');
        exit;
    }

    public function whatsapp() {
        header('Location: ' . BASEURL . '/wa');
        exit;
    }
}
