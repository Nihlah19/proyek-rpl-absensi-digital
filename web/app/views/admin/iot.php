<div class="w-full space-y-6">
    
    <!-- ═══════════════════════════════════════════════════════════════════════ -->
    <!-- HEADER & BREADCRUMB SECTION                                             -->
    <!-- ═══════════════════════════════════════════════════════════════════════ -->
    <!-- ═══════════════════════════════════════════════════════════════════════ -->
    <!-- HEADER SECTION                                                          -->
    <!-- ═══════════════════════════════════════════════════════════════════════ -->
    <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-3 bg-white dark:bg-slate-800 p-4 sm:p-5 rounded-xl border border-slate-200 dark:border-slate-700 shadow-xs">
        <div class="min-w-0">
            <h1 class="text-xl sm:text-2xl font-bold text-slate-900 dark:text-white tracking-tight">
                Konfigurasi mode ESP
            </h1>
        </div>
        <div class="flex items-center gap-2 shrink-0">
            <a href="<?= BASEURL; ?>/dashboard/admin" class="px-3 py-2 bg-slate-100 hover:bg-slate-200 dark:bg-slate-700 dark:hover:bg-slate-600 text-slate-700 dark:text-slate-200 rounded-lg text-xs font-semibold border border-slate-200 dark:border-slate-600 transition inline-flex items-center gap-1.5 shadow-xs">
                <i class="fa-solid fa-arrow-left text-[11px]"></i> Dashboard
            </a>
        </div>
    </div>

    <?php
    $devices = !empty($data['devices']) ? $data['devices'] : [];
    $activeDevice = $data['selectedDevice'] ?? (!empty($devices) ? $devices[0] : null);
    $activeIp = $activeDevice ? ($activeDevice->ip_address ?? '') : '';
    if ($activeIp === '-' || $activeIp === '0.0.0.0') $activeIp = '';
    
    $serverIp   = $data['serverIp'] ?? '192.168.1.100';
    $serverPort = $data['serverPort'] ?? '80';
    $serverHost = $data['serverHost'] ?? "http://{$serverIp}";
    $fullApiEndpoint = $data['fullApiEndpoint'] ?? (rtrim(BASEURL, '/') . '/api/iot/attendance/student');
    $heartbeatEndpoint = $data['heartbeatEndpoint'] ?? (rtrim(BASEURL, '/') . '/api/iot/heartbeat');
    $isLocalhost = (strpos(BASEURL, 'localhost') !== false || strpos(BASEURL, '127.0.0.1') !== false);
    $activeDevSecsAgo = ($activeDevice && isset($activeDevice->seconds_ago) && $activeDevice->seconds_ago !== null)
        ? max(0, (int)$activeDevice->seconds_ago)
        : 9999;
    $isRealtimeOnline = ($activeDevice && $activeDevice->iot_status === 'online' && $activeDevSecsAgo <= 90);
    $activeAppMode = $activeDevice ? ($activeDevice->app_mode ?? 'absen') : 'absen';
    ?>

    <!-- ═══════════════════════════════════════════════════════════════════════ -->
    <!-- TAB PEMILIHAN MODE ESP (CLIENT & AP)                                    -->
    <!-- ═══════════════════════════════════════════════════════════════════════ -->
    <div class="flex flex-col sm:flex-row items-stretch sm:items-center gap-1.5 bg-slate-100 dark:bg-slate-800/80 p-1 rounded-xl border border-slate-200 dark:border-slate-700 w-full lg:w-auto lg:self-start">
        <button type="button" id="tabModeClient" onclick="handleTabClick('client')"
                class="flex-1 lg:flex-none px-4 py-2 rounded-lg text-xs font-bold transition bg-white dark:bg-slate-700 text-slate-900 dark:text-white shadow-xs border border-slate-200/80 dark:border-slate-600 inline-flex items-center justify-center gap-2 text-center leading-snug cursor-pointer">
            <i class="fa-solid fa-wifi text-emerald-600 dark:text-emerald-400 shrink-0"></i>
            <span>1. Mode Client (Jaringan Sekolah & Ping ESP)</span>
        </button>
        <button type="button" id="tabModeAp" onclick="handleTabClick('ap')"
                class="flex-1 lg:flex-none px-4 py-2 rounded-lg text-xs font-bold transition text-slate-600 dark:text-slate-300 hover:text-slate-900 dark:hover:text-white inline-flex items-center justify-center gap-2 text-center leading-snug cursor-pointer">
            <i class="fa-solid fa-tower-broadcast text-amber-600 dark:text-amber-400 shrink-0"></i>
            <span>2. Mode Access Point (Hotspot Pengaturan)</span>
        </button>
    </div>

    <!-- ═══════════════════════════════════════════════════════════════════════ -->
    <!-- KONTEN TAB 1: MODE CLIENT (UJI PING & KONEKSI ESP)                      -->
    <!-- ═══════════════════════════════════════════════════════════════════════ -->
    <div id="sectionModeClient" class="space-y-6">
        <div class="grid grid-cols-1 lg:grid-cols-12 gap-6 items-start">
            
            <!-- Kolom Kiri: Status Koneksi & Input IP ESP -->
            <div class="lg:col-span-7 min-w-0 overflow-hidden bg-white dark:bg-slate-800 rounded-xl border border-slate-200 dark:border-slate-700 p-4 sm:p-5 shadow-xs space-y-4">
                
                <!-- Status Row -->
                <div class="flex flex-col sm:flex-row sm:items-start justify-between gap-3 sm:gap-4 pb-3 border-b border-slate-100 dark:border-slate-700 min-w-0">
                    <div class="min-w-0 flex-1">
                        <span class="text-[11px] font-bold text-slate-400 uppercase tracking-wider block">Status Koneksi Ping</span>
                        <div class="flex flex-wrap items-center gap-2 mt-1.5 min-w-0">
                            <span id="clientStatusBadge" class="inline-flex items-center gap-1.5 px-2.5 py-1 rounded-md text-xs font-bold bg-slate-100 dark:bg-slate-700 text-slate-600 dark:text-slate-300 border border-slate-200 dark:border-slate-600 max-w-full">
                                <span class="w-2 h-2 rounded-full bg-slate-400 shrink-0" id="clientStatusDot"></span>
                                <span id="clientStatusText" class="truncate">Belum Diuji</span>
                            </span>
                            <span id="clientLatencyBadge" class="text-xs font-mono font-medium text-slate-500 dark:text-slate-400 break-words"></span>
                        </div>
                    </div>
                    <div class="sm:text-right min-w-0 sm:max-w-[55%]">
                        <span class="text-[11px] font-bold text-slate-400 uppercase tracking-wider block">Target Host Server</span>
                        <span class="inline-block max-w-full break-all text-xs font-mono font-bold text-emerald-700 dark:text-emerald-400 bg-emerald-50 dark:bg-emerald-500/10 px-2.5 py-1 mt-1.5 rounded-md border border-emerald-200 dark:border-emerald-500/20 leading-relaxed" id="currentHostBadge"><?= htmlspecialchars($serverHost) ?></span>
                    </div>
                </div>

                <!-- Input IP Section -->
                <div class="min-w-0">
                    <label for="inputEspIp" class="block text-xs font-bold text-slate-700 dark:text-slate-300 uppercase tracking-wider mb-2">
                        Alamat IP ESP (Mode Client)
                    </label>
                    
                    <div class="flex flex-col sm:flex-row sm:flex-wrap items-stretch sm:items-center gap-2 min-w-0">
                        <div class="relative flex-1 min-w-0 sm:min-w-[190px]">
                            <div class="absolute inset-y-0 left-0 pl-3 flex items-center pointer-events-none text-slate-400">
                                <i class="fa-solid fa-network-wired text-xs"></i>
                            </div>
                            <input type="text" id="inputEspIp" value="<?= htmlspecialchars($activeIp) ?>"
                                   placeholder="Contoh: 192.168.1.50"
                                   class="w-full pl-9 pr-3 py-2 bg-slate-50 dark:bg-slate-900 border border-slate-300 dark:border-slate-600 rounded-lg text-xs font-mono font-semibold text-slate-800 dark:text-slate-100 focus:outline-none focus:border-emerald-600 focus:bg-white dark:focus:bg-slate-900 transition shadow-xs">
                        </div>
                        <div class="flex items-center gap-2 shrink-0">
                            <button type="button" onclick="pingEspDevice(false)" id="btnPingEsp"
                                    class="flex-1 sm:flex-none px-4 py-2 bg-emerald-600 hover:bg-emerald-700 text-white font-semibold rounded-lg text-xs transition shadow-xs inline-flex items-center justify-center gap-1.5 shrink-0 cursor-pointer">
                                <i class="fa-solid fa-bolt text-[11px]"></i> Cek Ping
                            </button>
                            <button type="button" onclick="saveEspIp()" id="btnSaveIp"
                                    class="flex-1 sm:flex-none px-3.5 py-2 bg-slate-100 hover:bg-slate-200 dark:bg-slate-700 dark:hover:bg-slate-600 border border-slate-200 dark:border-slate-600 text-slate-700 dark:text-slate-200 font-semibold rounded-lg text-xs transition shadow-xs inline-flex items-center justify-center gap-1.5 shrink-0 cursor-pointer">
                                <i class="fa-solid fa-floppy-disk text-[11px]"></i> Simpan IP
                            </button>
                        </div>
                    </div>
                </div>

                <!-- Alert Sinkronisasi Host Server ESP (Jika Berbeda) -->
                <div id="hostMismatchWarning" class="hidden p-3 bg-amber-50 dark:bg-amber-500/10 border border-amber-200 dark:border-amber-500/20 rounded-xl text-xs text-amber-950 dark:text-amber-200 flex flex-col sm:flex-row sm:items-center justify-between gap-3 shadow-xs min-w-0">
                    <div class="flex items-start sm:items-center gap-2.5 min-w-0">
                        <div class="w-7 h-7 rounded-lg bg-amber-100 dark:bg-amber-500/20 text-amber-800 dark:text-amber-300 flex items-center justify-center shrink-0">
                            <i class="fa-solid fa-triangle-exclamation text-xs"></i>
                        </div>
                        <div class="min-w-0">
                            <span class="font-bold text-amber-900 dark:text-amber-200 block break-words">Host ESP Berbeda: <span id="mismatchHostEsp" class="font-mono text-rose-600 dark:text-rose-400 break-all">192.168.4.100</span></span>
                            <span class="text-[11px] text-amber-800 dark:text-amber-300 block break-words">ESP mengirim data absen ke IP di atas. Samakan ke <strong class="break-all"><?= htmlspecialchars($serverHost) ?></strong>.</span>
                        </div>
                    </div>
                    <button type="button" onclick="syncHostToEsp()" id="btnSyncHost"
                            class="px-3 py-1.5 bg-amber-600 hover:bg-amber-700 text-white font-bold rounded-lg text-xs transition shadow-xs inline-flex items-center justify-center gap-1.5 shrink-0 cursor-pointer">
                        <i class="fa-solid fa-arrows-rotate text-[11px]"></i> Sinkronkan ke ESP
                    </button>
                </div>

            </div>

            <!-- Kolom Kanan: Status Layar LCD Fisik -->
            <div class="lg:col-span-5 min-w-0 overflow-hidden bg-white dark:bg-slate-800 rounded-xl border border-slate-200 dark:border-slate-700 p-4 sm:p-5 shadow-xs space-y-4">
                <div class="flex flex-wrap items-center justify-between gap-2">
                    <h3 class="text-xs sm:text-sm font-bold text-slate-800 dark:text-slate-100 uppercase tracking-wider">Status Tampilan LCD Fisik</h3>
                    <span class="text-[11px] font-mono text-slate-500 dark:text-slate-400 bg-slate-100 dark:bg-slate-700 px-2 py-0.5 rounded border border-slate-200 dark:border-slate-600 shrink-0">LCD 16x2</span>
                </div>

                <!-- Info Box Tampilan LCD Sederhana & Bersih -->
                <div class="p-3.5 sm:p-4 bg-slate-50 dark:bg-slate-900/60 rounded-xl border border-slate-200 dark:border-slate-700 font-mono text-xs space-y-2 overflow-hidden">
                    <div class="flex flex-wrap items-center justify-between gap-2 border-b border-slate-200 dark:border-slate-700/80 pb-2 text-slate-700 dark:text-slate-200 min-w-0" id="lcdPreviewLine1">
                        <?php if ($isRealtimeOnline && $activeAppMode === 'regis'): ?>
                            <span class="break-words">MODE REGISTRASI</span>
                            <span class="text-[10px] text-amber-600 dark:text-amber-400 font-sans font-bold shrink-0">REGIS</span>
                        <?php elseif ($isRealtimeOnline): ?>
                            <span class="break-words">Sistem Absensi</span>
                            <span class="text-[10px] text-emerald-600 dark:text-emerald-400 font-sans font-bold shrink-0">READY</span>
                        <?php else: ?>
                            <span class="break-words">IP ESP (Client):</span>
                            <span class="text-[10px] text-slate-400 font-sans font-bold shrink-0">STANDBY</span>
                        <?php endif; ?>
                    </div>
                    <div class="flex flex-wrap items-center justify-between gap-2 text-slate-800 dark:text-slate-100 font-bold min-w-0" id="lcdPreviewLine2">
                        <?php if ($isRealtimeOnline && $activeAppMode === 'regis'): ?>
                            <span class="break-all">Tempel Krtu Baru</span>
                            <span class="text-[10px] text-amber-500 shrink-0"><i class="fa-solid fa-id-card text-[10px]"></i></span>
                        <?php elseif ($isRealtimeOnline): ?>
                            <span class="break-all">Tempelkan Kartu</span>
                            <span class="text-[10px] text-emerald-500 shrink-0"><i class="fa-solid fa-wifi text-[10px]"></i></span>
                        <?php else: ?>
                            <span class="break-all">IP: <?= htmlspecialchars($activeIp ?: '192.168.1.15') ?></span>
                            <span class="text-[10px] text-slate-400 shrink-0"><i class="fa-solid fa-wifi text-[10px]"></i></span>
                        <?php endif; ?>
                    </div>
                </div>

                <!-- Tombol Tindakan & Pilih Mode Scan/Regis -->
                <div class="grid grid-cols-2 gap-2 pt-1">
                    <button type="button" id="btnIotModeAbsen" onclick="requestAppMode('absen')" class="px-3 py-2 <?= $activeAppMode !== 'regis' ? 'bg-emerald-600 text-white border-emerald-600' : 'bg-slate-100 hover:bg-slate-200 dark:bg-slate-700 dark:hover:bg-slate-600 text-slate-700 dark:text-slate-200 border-slate-200 dark:border-slate-600' ?> border font-semibold rounded-lg text-xs transition cursor-pointer inline-flex items-center justify-center gap-1.5 shadow-xs">
                        <i class="fa-solid fa-clipboard-check text-[11px]"></i> Mode Scan Absen
                    </button>
                    <button type="button" id="btnIotModeRegis" onclick="requestAppMode('regis')" class="px-3 py-2 <?= $activeAppMode === 'regis' ? 'bg-amber-500 text-white border-amber-500' : 'bg-slate-100 hover:bg-slate-200 dark:bg-slate-700 dark:hover:bg-slate-600 text-slate-700 dark:text-slate-200 border-slate-200 dark:border-slate-600' ?> border font-semibold rounded-lg text-xs transition cursor-pointer inline-flex items-center justify-center gap-1.5 shadow-xs">
                        <i class="fa-solid fa-id-card text-[11px]"></i> Mode Regis Kartu
                    </button>
                </div>
                <div class="flex flex-col sm:flex-row items-stretch sm:items-center gap-2">
                    <button type="button" onclick="testCardScanAnimation()" class="flex-1 px-3 py-2 bg-slate-100 hover:bg-slate-200 dark:bg-slate-700 dark:hover:bg-slate-600 border border-slate-200 dark:border-slate-600 text-slate-700 dark:text-slate-200 font-semibold rounded-lg text-xs transition cursor-pointer inline-flex items-center justify-center gap-1.5 shadow-xs">
                        <i class="fa-solid fa-display text-emerald-600 dark:text-emerald-400 text-[11px]"></i> Tes Simulasi LCD
                    </button>
                    <button type="button" onclick="requestSwitchMode('ap')" class="px-3 py-2 bg-amber-50 hover:bg-amber-100 dark:bg-amber-500/10 dark:hover:bg-amber-500/20 border border-amber-200 dark:border-amber-500/30 text-amber-800 dark:text-amber-300 font-semibold rounded-lg text-xs transition cursor-pointer inline-flex items-center justify-center gap-1.5 shadow-xs shrink-0">
                        <i class="fa-solid fa-tower-broadcast text-amber-600 dark:text-amber-400 text-[10px]"></i> Beralih ke AP
                    </button>
                </div>
            </div>

        </div>

        <!-- Input Hidden untuk referensi ID dan IP Perangkat Aktif -->
        <input type="hidden" id="formDeviceId" value="<?= $activeDevice ? $activeDevice->id : 1 ?>">
        <input type="hidden" id="formHiddenIp" value="<?= htmlspecialchars($activeIp) ?>">

    </div>

    <!-- ═══════════════════════════════════════════════════════════════════════ -->
    <!-- KONTEN TAB 2: MODE ACCESS POINT (GANTI WI-FI & SANDI ESP)               -->
    <!-- ═══════════════════════════════════════════════════════════════════════ -->
    <div id="sectionModeAp" class="hidden space-y-6">
        
        <!-- Bar Status Mode AP -->
        <div class="bg-amber-50 dark:bg-amber-500/10 border border-amber-200 dark:border-amber-500/20 rounded-xl p-4 shadow-xs">
            <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-4">
                <div class="flex items-center gap-3">
                    <div class="w-8 h-8 rounded-lg bg-amber-100 dark:bg-amber-500/20 text-amber-800 dark:text-amber-300 flex items-center justify-center shrink-0 border border-amber-200 dark:border-amber-500/30 text-sm">
                        <i class="fa-solid fa-tower-broadcast"></i>
                    </div>
                    <div>
                        <h3 class="text-xs sm:text-sm font-bold text-amber-950 dark:text-amber-200">Mode Access Point (Hotspot Pengaturan AP+STA)</h3>
                        <p class="text-[11px] text-amber-800 dark:text-amber-300">Hotspot <span class="font-mono font-semibold">ESP-ABSENSI-RFID</span> bisa diaktifkan kapan saja tanpa ESP harus logout dari Wi-Fi (Mode AP+STA selama 5 menit).</p>
                    </div>
                </div>

                <div class="flex flex-wrap items-center gap-2 shrink-0">
                    <button type="button" id="btnCheckApStatus" onclick="checkIfConnectedToClient()"
                            class="px-3 py-2 bg-emerald-600 hover:bg-emerald-700 text-white font-semibold rounded-lg text-xs transition shadow-xs inline-flex items-center gap-1.5 cursor-pointer">
                        <i id="iconCheckApStatus" class="fa-solid fa-arrows-rotate text-[11px]"></i>
                        <span>Cek Status Terhubung</span>
                    </button>
                    <button type="button" onclick="requestSwitchMode('client')"
                            class="px-3 py-2 bg-slate-700 hover:bg-slate-800 text-white font-semibold rounded-lg text-xs transition shadow-xs inline-flex items-center gap-1.5 cursor-pointer">
                        <i class="fa-solid fa-arrow-rotate-left text-[11px]"></i>
                        <span>Kembali ke Client</span>
                    </button>
                    <div class="bg-white dark:bg-slate-800 px-3 py-1 rounded-lg border border-amber-200 dark:border-amber-500/30 text-center shrink-0 shadow-xs">
                        <span class="text-[9px] font-bold text-slate-400 uppercase tracking-wider block">Timer AP</span>
                        <span class="text-xs font-mono font-bold text-amber-800 dark:text-amber-400" id="apTimerDisplay">05:00</span>
                    </div>
                </div>
            </div>
        </div>

        <!-- Grid Kredensial Wi-Fi AP & Info Layar LCD -->
        <div class="grid grid-cols-1 lg:grid-cols-12 gap-6 items-start">
            
            <!-- Kolom Kiri: Kredensial Hotspot ESP -->
            <div class="lg:col-span-7 min-w-0 overflow-hidden bg-white dark:bg-slate-800 rounded-xl border border-slate-200 dark:border-slate-700 p-4 sm:p-5 shadow-xs space-y-4">
                <div class="flex flex-wrap items-center justify-between gap-2 pb-3 border-b border-slate-100 dark:border-slate-700">
                    <h3 class="text-xs sm:text-sm font-bold text-slate-800 dark:text-slate-100 uppercase tracking-wider">Kredensial Wi-Fi Hotspot</h3>
                    <span class="text-[11px] font-mono text-amber-800 dark:text-amber-400 bg-amber-50 dark:bg-amber-500/10 px-2 py-0.5 rounded border border-amber-200 dark:border-amber-500/20 shrink-0">192.168.4.1</span>
                </div>

                <div class="grid grid-cols-1 sm:grid-cols-2 gap-3 min-w-0">
                    <div class="p-3.5 rounded-lg bg-slate-50 dark:bg-slate-900 border border-slate-200 dark:border-slate-700 min-w-0">
                        <span class="text-[10px] font-bold text-slate-400 uppercase tracking-wider block mb-1">Nama Wi-Fi (SSID)</span>
                        <div class="flex items-center justify-between gap-2 min-w-0">
                            <span class="text-xs font-mono font-bold text-slate-800 dark:text-slate-100 break-all">ESP-ABSENSI-RFID</span>
                            <button type="button" onclick="copyToClipboard('ESP-ABSENSI-RFID', this)" class="text-slate-400 hover:text-slate-700 dark:hover:text-slate-200 p-1 rounded hover:bg-slate-200 dark:hover:bg-slate-700 text-xs transition cursor-pointer shrink-0" title="Salin">
                                <i class="fa-regular fa-copy"></i>
                            </button>
                        </div>
                    </div>

                    <div class="p-3.5 rounded-lg bg-slate-50 dark:bg-slate-900 border border-slate-200 dark:border-slate-700 min-w-0">
                        <span class="text-[10px] font-bold text-slate-400 uppercase tracking-wider block mb-1">Kata Sandi Wi-Fi</span>
                        <div class="flex items-center justify-between gap-2 min-w-0">
                            <span class="text-xs font-mono font-bold text-slate-800 dark:text-slate-100 break-all">12345678</span>
                            <button type="button" onclick="copyToClipboard('12345678', this)" class="text-slate-400 hover:text-slate-700 dark:hover:text-slate-200 p-1 rounded hover:bg-slate-200 dark:hover:bg-slate-700 text-xs transition cursor-pointer shrink-0" title="Salin">
                                <i class="fa-regular fa-copy"></i>
                            </button>
                        </div>
                    </div>

                    <div class="sm:col-span-2 p-3.5 rounded-lg bg-emerald-50/60 dark:bg-emerald-500/10 border border-emerald-200 dark:border-emerald-500/20 flex flex-col sm:flex-row sm:items-center justify-between gap-3 min-w-0">
                        <div class="min-w-0">
                            <span class="text-[10px] font-bold text-emerald-800 dark:text-emerald-400 uppercase tracking-wider block">Web Portal Konfigurasi</span>
                            <a href="http://192.168.4.1" target="_blank" class="text-xs font-mono font-bold text-emerald-700 dark:text-emerald-400 hover:underline inline-flex items-center gap-1.5 break-all">
                                <span>http://192.168.4.1</span>
                                <i class="fa-solid fa-arrow-up-right-from-square text-[10px] shrink-0"></i>
                            </a>
                        </div>
                        <a href="http://192.168.4.1" target="_blank" class="px-3 py-1.5 bg-white dark:bg-slate-800 hover:bg-emerald-50 text-emerald-800 dark:text-emerald-300 rounded-lg text-xs font-semibold border border-emerald-200 dark:border-emerald-500/30 shadow-xs transition text-center shrink-0">
                            Buka Portal
                        </a>
                    </div>
                </div>
            </div>

            <!-- Kolom Kanan: Info LCD Layar AP -->
            <div class="lg:col-span-5 min-w-0 overflow-hidden bg-white dark:bg-slate-800 rounded-xl border border-slate-200 dark:border-slate-700 p-4 sm:p-5 shadow-xs space-y-4">
                <div class="flex flex-wrap items-center justify-between gap-2">
                    <h3 class="text-xs sm:text-sm font-bold text-slate-800 dark:text-slate-100 uppercase tracking-wider">Layar LCD (Mode AP)</h3>
                    <span class="text-[11px] font-mono text-amber-700 dark:text-amber-400 bg-amber-50 dark:bg-amber-500/10 px-2 py-0.5 rounded border border-amber-200 dark:border-amber-500/20 shrink-0">Hotspot</span>
                </div>

                <div class="p-3.5 sm:p-4 bg-slate-50 dark:bg-slate-900/60 rounded-xl border border-slate-200 dark:border-slate-700 font-mono text-xs space-y-2 overflow-hidden">
                    <div class="flex flex-wrap items-center justify-between gap-2 border-b border-slate-200 dark:border-slate-700/80 pb-2 text-slate-700 dark:text-slate-200">
                        <span class="break-words">AP: ESP-ABSENSI</span>
                        <span class="text-[10px] text-amber-600 dark:text-amber-400 font-sans font-bold shrink-0">5 MENIT</span>
                    </div>
                    <div class="flex flex-wrap items-center justify-between gap-2 text-slate-800 dark:text-slate-100 font-bold">
                        <span class="break-words">PW: 12345678</span>
                        <span class="text-[10px] text-slate-400 shrink-0"><i class="fa-solid fa-tower-broadcast text-[10px]"></i></span>
                    </div>
                </div>
            </div>

        </div>

    </div>

    <!-- ═══════════════════════════════════════════════════════════════════════ -->
    <!-- RIWAYAT DIAGNOSTIK & LOG PING JARINGAN (MINIMALIS MONOSPACE)            -->
    <!-- ═══════════════════════════════════════════════════════════════════════ -->
    <div class="bg-white dark:bg-slate-800 rounded-xl border border-slate-200 dark:border-slate-700 p-4 sm:p-5 shadow-xs overflow-hidden">
        <div class="flex flex-wrap items-center justify-between gap-2 mb-3">
            <div class="flex items-center gap-2 text-slate-700 dark:text-slate-200 text-xs font-bold uppercase tracking-wider min-w-0">
                <i class="fa-solid fa-terminal text-emerald-600 dark:text-emerald-400 shrink-0"></i>
                <span class="truncate">Log Diagnostik Jaringan & Aktivitas IoT</span>
            </div>
            <div class="flex items-center gap-2 shrink-0">
                <span class="text-[11px] text-slate-400 font-mono" id="logCountBadge">1 entri</span>
                <button type="button" onclick="clearConsoleLog()" class="text-xs text-slate-400 hover:text-slate-600 dark:hover:text-slate-200 font-medium px-2 py-0.5 rounded hover:bg-slate-100 dark:hover:bg-slate-700 transition cursor-pointer">
                    Bersihkan Log
                </button>
            </div>
        </div>

        <div id="pingLogConsole" class="bg-slate-900 dark:bg-slate-950 rounded-lg p-3 font-mono text-xs text-slate-300 max-h-48 overflow-y-auto overflow-x-auto break-words space-y-1 border border-slate-800">
            <div class="text-slate-500">[System Ready] Menunggu pengujian konektivitas perangkat ESP...</div>
        </div>
    </div>

</div>

<!-- ═══════════════════════════════════════════════════════════════════════════ -->
<!-- SCRIPT LOGIKA JAVASCRIPT & SINKRONISASI REALTIME                            -->
<!-- ═══════════════════════════════════════════════════════════════════════════ -->
<script>
const BASE_URL = '<?= rtrim(BASEURL, "/") ?>';
const SERVER_HOST = '<?= htmlspecialchars($serverHost) ?>';
let allDevices = <?= json_encode($devices) ?>;
let currentDeviceId = <?= $activeDevice ? (int)$activeDevice->id : 1 ?>;
let currentActiveMode = 'client';
let apTimerInterval = null;
let apRemainingSeconds = 300;
let statusPollingInterval = null;
let sawApActiveInTab2 = false;
let logCounter = 1;

// ── Utilitas Logging ke Dark Terminal ─────────────────────────────────────────
function logToConsole(msg, type = 'info') {
    const con = document.getElementById('pingLogConsole');
    if (!con) return;
    const now = new Date().toLocaleTimeString('id-ID');
    const color = type === 'success' ? 'text-emerald-400' 
                : (type === 'error' ? 'text-rose-400' 
                : (type === 'warn' ? 'text-amber-400' 
                : 'text-slate-300'));
    
    const icon = type === 'success' ? '<i class="fa-solid fa-check text-[10px] mr-1"></i>' 
               : (type === 'error' ? '<i class="fa-solid fa-xmark text-[10px] mr-1"></i>' 
               : (type === 'warn' ? '<i class="fa-solid fa-triangle-exclamation text-[10px] mr-1"></i>' 
               : '<i class="fa-solid fa-angle-right text-[10px] mr-1"></i>'));

    const div = document.createElement('div');
    div.className = `${color} leading-relaxed`;
    div.innerHTML = `<span class="text-slate-500 font-normal">[${now}]</span> ${icon}${msg}`;
    con.appendChild(div);
    con.scrollTop = con.scrollHeight;

    logCounter++;
    const countBadge = document.getElementById('logCountBadge');
    if (countBadge) countBadge.textContent = `${logCounter} entri`;
}

function clearConsoleLog() {
    const con = document.getElementById('pingLogConsole');
    if (con) {
        con.innerHTML = '<div class="text-slate-500">[System Log Cleaned] Siap menerima log diagnostik baru...</div>';
    }
    logCounter = 0;
    const countBadge = document.getElementById('logCountBadge');
    if (countBadge) countBadge.textContent = '0 entri';
}

// ── Switch Perangkat Aktif ───────────────────────────────────────────────────
function changeActiveDevice(deviceId) {
    const dev = allDevices.find(d => d.id == deviceId);
    if (!dev) return;

    currentDeviceId = dev.id;
    const formDevId = document.getElementById('formDeviceId');
    if (formDevId) formDevId.value = dev.id;

    // Update Label Header (jika elemen tersedia di DOM)
    const elCode = document.getElementById('labelDeviceCode');
    if (elCode) elCode.textContent = dev.device_code;
    const elLoc = document.getElementById('labelDeviceLocation');
    if (elLoc) elLoc.textContent = dev.location || 'Gerbang Utama';
    const elSeen = document.getElementById('labelLastSeen');
    if (elSeen) elSeen.textContent = dev.last_seen || '-';

    // Status Badge
    const isOnline = (dev.iot_status === 'online');
    const statusBadge = document.getElementById('badgeDeviceStatus');
    const statusDot = document.getElementById('dotDeviceStatus');
    const statusText = document.getElementById('textDeviceStatus');
    if (statusBadge) {
        if (isOnline) {
            statusBadge.className = 'inline-flex items-center gap-1.5 px-2.5 py-1 rounded-md text-xs font-bold bg-emerald-50 dark:bg-emerald-500/10 text-emerald-700 dark:text-emerald-400 border border-emerald-200 dark:border-emerald-500/20';
            if (statusDot) statusDot.className = 'w-2 h-2 rounded-full bg-emerald-500 animate-pulse';
            if (statusText) statusText.textContent = 'ONLINE';
        } else {
            statusBadge.className = 'inline-flex items-center gap-1.5 px-2.5 py-1 rounded-md text-xs font-bold bg-slate-100 dark:bg-slate-700 text-slate-600 dark:text-slate-300 border border-slate-200 dark:border-slate-600';
            if (statusDot) statusDot.className = 'w-2 h-2 rounded-full bg-slate-400';
            if (statusText) statusText.textContent = 'OFFLINE';
        }
    }

    // Input IP & Display
    const cleanIp = (dev.ip_address && dev.ip_address !== '-' && dev.ip_address !== '0.0.0.0') ? dev.ip_address : '';
    const inputEspIp = document.getElementById('inputEspIp');
    if (inputEspIp) inputEspIp.value = cleanIp;
    const formHiddenIp = document.getElementById('formHiddenIp');
    if (formHiddenIp) formHiddenIp.value = cleanIp;

    // LCD Line 2
    const lcdLine2 = document.getElementById('lcdPreviewLine2');
    if (lcdLine2) {
        lcdLine2.innerHTML = `<span>IP: ${cleanIp || '192.168.1.15'}</span><span class="text-[10px] text-slate-400"><i class="fa-solid fa-wifi text-[10px]"></i></span>`;
    }

    logToConsole(`Beralih ke perangkat: ${dev.device_code} (${dev.device_name})`);

    // Otomatis uji ping jika ada IP
    if (cleanIp) {
        pingEspDevice(true);
    }
}

// ── Tab Management (Client & AP) ─────────────────────────────────────────────
async function handleTabClick(mode) {
    if (mode === currentActiveMode) return;
    const prevMode = currentActiveMode;

    if (mode === 'ap') {
        sawApActiveInTab2 = false;
        switchIotMode('ap');
        const kirim = confirm(`Aktifkan Mode Access Point (AP+STA) di ESP sekarang?\n\nESP tetap terhubung ke Wi-Fi sekolah/rumah (tidak logout) sambil memancarkan hotspot 'ESP-ABSENSI-RFID' (192.168.4.1) selama 5 menit.\n\nKlik OK untuk mengirim perintah ke ESP, atau Batal untuk melihat info hotspot saja.`);
        if (kirim) {
            await requestSwitchMode('ap', false);
        }
    } else {
        switchIotMode('client');
        if (prevMode === 'ap') {
            const kirim = confirm("Tutup Hotspot AP dan kembalikan ESP ke Mode Client saja?\n\n(Wi-Fi utama ESP tetap tersambung).");
            if (kirim) {
                await requestSwitchMode('client', false);
            }
        }
    }
}

function switchIotMode(mode) {
    currentActiveMode = mode;
    const secClient = document.getElementById('sectionModeClient');
    const secAp     = document.getElementById('sectionModeAp');

    const tabClient = document.getElementById('tabModeClient');
    const tabAp     = document.getElementById('tabModeAp');

    const activeClasses = "flex-1 lg:flex-none px-4 py-2 rounded-lg text-xs font-bold transition bg-white dark:bg-slate-700 text-slate-900 dark:text-white shadow-xs border border-slate-200/80 dark:border-slate-600 inline-flex items-center justify-center gap-2 text-center leading-snug cursor-pointer";
    const inactiveClasses = "flex-1 lg:flex-none px-4 py-2 rounded-lg text-xs font-bold transition text-slate-600 dark:text-slate-300 hover:text-slate-900 dark:hover:text-white inline-flex items-center justify-center gap-2 text-center leading-snug cursor-pointer";

    if (secClient) secClient.classList.add('hidden');
    if (secAp) secAp.classList.add('hidden');

    if (tabClient) tabClient.className = inactiveClasses;
    if (tabAp) tabAp.className = inactiveClasses;

    if (mode === 'client') {
        if (secClient) secClient.classList.remove('hidden');
        if (tabClient) tabClient.className = activeClasses;
        stopApTimer();
        logToConsole("Mode aktif: Mode Client (Jaringan Sekolah & Ping ESP)");
    } else if (mode === 'ap') {
        if (secAp) secAp.classList.remove('hidden');
        if (tabAp) tabAp.className = activeClasses;
        startApTimer();
        logToConsole("Mode aktif: Mode Access Point (Hotspot Pengaturan)", 'warn');
    }
}

// ── Timer Countdown 5 Menit Mode AP ──────────────────────────────────────────
function startApTimer() {
    stopApTimer();
    apRemainingSeconds = 300;
    updateTimerDisplay();
    apTimerInterval = setInterval(() => {
        apRemainingSeconds--;
        updateTimerDisplay();
        if (apRemainingSeconds <= 0) {
            stopApTimer();
            logToConsole("Batas waktu 5 menit Mode AP telah selesai. ESP otomatis kembali ke Mode Client.", 'warn');
            alert("Batas waktu 5 menit Mode AP telah selesai. Mikrokontroler otomatis kembali ke Mode Client.");
            switchIotMode('client');
        }
    }, 1000);
}

function stopApTimer() {
    if (apTimerInterval) {
        clearInterval(apTimerInterval);
        apTimerInterval = null;
    }
}

function updateTimerDisplay() {
    const mins = Math.floor(apRemainingSeconds / 60);
    const secs = apRemainingSeconds % 60;
    const str = `${String(mins).padStart(2, '0')}:${String(secs).padStart(2, '0')}`;
    const el = document.getElementById('apTimerDisplay');
    if (el) el.textContent = str;
}

async function checkIfConnectedToClient() {
    const btn = document.getElementById('btnCheckApStatus');
    const icon = document.getElementById('iconCheckApStatus');
    if (icon) icon.classList.add('fa-spin');
    if (btn) btn.disabled = true;

    logToConsole("Memeriksa apakah ESP telah selesai konfigurasi AP dan terhubung ke Wi-Fi...");
    await refreshDeviceState();

    if (icon) icon.classList.remove('fa-spin');
    if (btn) btn.disabled = false;

    const dev = allDevices.find(d => d.id == currentDeviceId);
    const secsAgo = (dev && dev.seconds_ago !== undefined && dev.seconds_ago !== null) ? parseInt(dev.seconds_ago, 10) : 9999;
    const isFreshOnline = Boolean(dev && dev.iot_status === 'online' && secsAgo <= 90 && dev.ip_address && dev.ip_address !== '-' && dev.ip_address !== '0.0.0.0' && dev.ip_address !== '192.168.4.1');
    if (isFreshOnline) {
        logToConsole(`ESP terdeteksi online di Mode Client dengan IP: ${dev.ip_address} (Heartbeat ${Math.max(0, secsAgo)}d lalu).`, 'success');
        alert(`ESP Terhubung ke Wi-Fi!\nIP Mikrokontroler: ${dev.ip_address}\nHeartbeat terakhir: ${Math.max(0, secsAgo)} detik lalu.\n\nHalaman akan otomatis beralih ke Mode Client.`);
        switchIotMode('client');
        const inputIp = document.getElementById('inputEspIp');
        if (inputIp) inputIp.value = dev.ip_address;
        pingEspDevice(false);
    } else {
        alert("ESP belum terdeteksi online (Heartbeat HTTPS baru belum masuk). Jika baru saja mengirim konfigurasi AP atau mengganti kabel/firmware, tunggu 10-15 detik hingga ESP terhubung lalu klik Cek Status lagi.");
    }
}

// ── Fungsi Ping ESP & Sinkronisasi Live ───────────────────────────────────────
async function pingEspDevice(silent = false) {
    const inputIp = document.getElementById('inputEspIp');
    let ip = inputIp ? inputIp.value.trim() : '';
    ip = ip.replace(/^https?:\/\//i, '').replace(/\/.*$/, '').trim();
    if (inputIp) inputIp.value = ip;

    const btn = document.getElementById('btnPingEsp');
    const topIcon = document.getElementById('topRefreshIcon');
    const statusBadge = document.getElementById('clientStatusBadge');
    const statusDot = document.getElementById('clientStatusDot');
    const statusText = document.getElementById('clientStatusText');
    const latencyBadge = document.getElementById('clientLatencyBadge');
    const lcdLine1 = document.getElementById('lcdPreviewLine1');
    const lcdLine2 = document.getElementById('lcdPreviewLine2');

    if (!ip) {
        if (!silent) alert("Silakan masukkan alamat IP ESP terlebih dahulu!");
        return;
    }

    if (lcdLine1 && lcdLine2) {
        lcdLine1.innerHTML = `<span>IP ESP (Client):</span><span class="text-[10px] text-amber-500 font-bold">UJI PING</span>`;
        lcdLine2.innerHTML = `<span>IP: ${ip}</span><span class="text-[10px] text-slate-400"><i class="fa-solid fa-spinner fa-spin text-[10px]"></i></span>`;
    }

    if (btn) {
        btn.disabled = true;
        btn.innerHTML = `<i class="fa-solid fa-spinner fa-spin text-[11px]"></i> Memeriksa...`;
    }
    if (topIcon) topIcon.classList.add('fa-spin');

    const isHttpsCloud = window.location.protocol === 'https:' && !['localhost', '127.0.0.1'].includes(window.location.hostname);
    logToConsole(isHttpsCloud
        ? `Memeriksa koneksi ESP (${ip}) via Cloud Heartbeat (${SERVER_HOST})...`
        : `Mengirim uji ping ke http://${ip}/ping ...`);

    try {
        const formData = new FormData();
        formData.append('ip', ip);
        formData.append('device_id', currentDeviceId);

        const res = await fetch(`${BASE_URL}/admin/iot_ping`, {
            method: 'POST',
            body: formData
        });
        const json = await res.json();

        if (json.success && json.status === 'connected') {
            const activeIp = json.ip || ip;
            if (inputEspIp && activeIp && document.activeElement !== inputEspIp) {
                inputEspIp.value = activeIp;
                const hiddenIp = document.getElementById('formHiddenIp');
                if (hiddenIp) hiddenIp.value = activeIp;
            }
            if (statusBadge) statusBadge.className = "inline-flex items-center gap-1.5 px-2.5 py-1 rounded-md text-xs font-bold bg-emerald-50 dark:bg-emerald-500/10 text-emerald-700 dark:text-emerald-400 border border-emerald-200 dark:border-emerald-500/20 shadow-xs max-w-full";
            if (statusDot) statusDot.className = "w-2 h-2 rounded-full bg-emerald-500 animate-pulse shrink-0";
            if (statusText) statusText.textContent = (json.via === 'cloud_heartbeat') ? "CONNECTED (CLOUD)" : "CONNECTED";
            if (latencyBadge) {
                latencyBadge.textContent = (json.via === 'cloud_heartbeat' && json.seconds_ago !== undefined)
                    ? `${json.latency} ms • Heartbeat ${json.seconds_ago}d lalu`
                    : `${json.latency} ms`;
                latencyBadge.className = "text-xs font-mono font-bold text-emerald-600 dark:text-emerald-400 break-words";
            }

            // Update status di header bar
            const badgeTop = document.getElementById('badgeDeviceStatus');
            const dotTop = document.getElementById('dotDeviceStatus');
            const textTop = document.getElementById('textDeviceStatus');
            if (badgeTop) badgeTop.className = 'inline-flex items-center gap-1.5 px-2.5 py-1 rounded-md text-xs font-bold bg-emerald-50 dark:bg-emerald-500/10 text-emerald-700 dark:text-emerald-400 border border-emerald-200 dark:border-emerald-500/20';
            if (dotTop) dotTop.className = 'w-2 h-2 rounded-full bg-emerald-500 animate-pulse';
            if (textTop) textTop.textContent = 'ONLINE';

            // LCD status
            if (lcdLine1 && lcdLine2) {
                const espAppMode = (json.esp_data && json.esp_data.app_mode) ? json.esp_data.app_mode : 'absen';
                lcdLine1.innerHTML = `<span>Connected!</span><span class="text-[10px] text-emerald-600 dark:text-emerald-400 font-bold">OK</span>`;
                lcdLine2.innerHTML = `<span>Web Terhubung</span><span class="text-[10px] text-slate-400"><i class="fa-solid fa-wifi"></i></span>`;
                setTimeout(() => {
                    if (espAppMode === 'regis') {
                        lcdLine1.innerHTML = `<span>MODE REGISTRASI</span><span class="text-[10px] text-amber-600 dark:text-amber-400 font-bold">REGIS</span>`;
                        lcdLine2.innerHTML = `<span>Tempel Krtu Baru</span><span class="text-[10px] text-amber-500"><i class="fa-solid fa-id-card"></i></span>`;
                    } else {
                        lcdLine1.innerHTML = `<span>Sistem Absensi</span><span class="text-[10px] text-emerald-600 dark:text-emerald-400 font-bold">READY</span>`;
                        lcdLine2.innerHTML = `<span>Tempelkan Kartu</span><span class="text-[10px] text-emerald-500"><i class="fa-solid fa-wifi"></i></span>`;
                    }
                }, 2000);
            }

            // Cek host mismatch (skip jika terkoneksi via cloud heartbeat karena host pasti cocok)
            const espHost = (json.esp_data && json.esp_data.server_host) ? json.esp_data.server_host : '';
            const hostSyncBox = document.getElementById('hostMismatchWarning');
            const mismatchEl = document.getElementById('mismatchHostEsp');
            if (hostSyncBox && mismatchEl) {
                if (json.via !== 'cloud_heartbeat' && espHost && espHost.replace(/\/$/, '').toLowerCase() !== SERVER_HOST.replace(/\/$/, '').toLowerCase()) {
                    hostSyncBox.classList.remove('hidden');
                    mismatchEl.textContent = espHost;
                    logToConsole(`Host di ESP (${espHost}) berbeda dengan Server (${SERVER_HOST}). Klik 'Sinkronkan ke ESP'.`, 'warn');
                } else {
                    hostSyncBox.classList.add('hidden');
                }
            }

            logToConsole(json.message || `Ping sukses: ${activeIp} CONNECTED (${json.latency} ms).`, 'success');
        } else {
            if (statusBadge) statusBadge.className = "inline-flex items-center gap-1.5 px-2.5 py-1 rounded-md text-xs font-bold bg-rose-50 dark:bg-rose-500/10 text-rose-700 dark:text-rose-400 border border-rose-200 dark:border-rose-500/20 shadow-xs max-w-full";
            if (statusDot) statusDot.className = "w-2 h-2 rounded-full bg-rose-600 shrink-0";
            if (statusText) statusText.textContent = "DISCONNECTED";
            if (latencyBadge) {
                latencyBadge.textContent = (json.via === 'cloud_heartbeat') ? "No Heartbeat" : "Timeout";
                latencyBadge.className = "text-xs font-mono font-bold text-rose-600 dark:text-rose-400 break-words";
            }

            logToConsole(`Ping gagal: ${json.message || (ip + ' tidak merespon (Host Unreachable).')}`, 'error');
        }
    } catch (err) {
        if (statusBadge) statusBadge.className = "inline-flex items-center gap-1.5 px-2.5 py-1 rounded-md text-xs font-bold bg-rose-50 dark:bg-rose-500/10 text-rose-700 dark:text-rose-400 border border-rose-200 dark:border-rose-500/20 shadow-xs max-w-full";
        if (statusDot) statusDot.className = "w-2 h-2 rounded-full bg-rose-600 shrink-0";
        if (statusText) statusText.textContent = "DISCONNECTED";
        if (latencyBadge) {
            latencyBadge.textContent = "Error";
            latencyBadge.className = "text-xs font-mono font-bold text-rose-600 dark:text-rose-400 break-words";
        }
        logToConsole(`Error koneksi ping: ${err.message}`, 'error');
    } finally {
        if (btn) {
            btn.disabled = false;
            btn.innerHTML = `<i class="fa-solid fa-bolt text-[11px]"></i> Cek Ping`;
        }
        if (topIcon) topIcon.classList.remove('fa-spin');
    }
}

// ── Simpan Alamat IP ke Database ─────────────────────────────────────────────
async function saveEspIp() {
    const ip = document.getElementById('inputEspIp').value.trim();
    const btn = document.getElementById('btnSaveIp');
    if (!ip) {
        alert("Masukkan IP terlebih dahulu!");
        return;
    }

    btn.disabled = true;
    btn.innerHTML = `<i class="fa-solid fa-spinner fa-spin text-[11px]"></i> Menyimpan...`;

    try {
        const fd = new FormData();
        fd.append('id', currentDeviceId);
        fd.append('ip', ip);

        const res = await fetch(`${BASE_URL}/admin/iot_save_ip`, {
            method: 'POST',
            body: fd
        });
        const json = await res.json();
        if (json.success) {
            document.getElementById('formHiddenIp').value = ip;
            logToConsole(`Alamat IP ${ip} tersimpan ke database`, 'success');
            alert(json.message);
        } else {
            alert(json.message || "Gagal menyimpan IP");
        }
    } catch (e) {
        alert("Terjadi kesalahan saat menyimpan IP.");
        logToConsole("Gagal menyimpan IP ke server", 'error');
    } finally {
        btn.disabled = false;
        btn.innerHTML = `<i class="fa-solid fa-floppy-disk text-[11px]"></i> Simpan IP`;
    }
}

// ── Sinkronkan Host Server Komputer ke ESP ──────────────────────────────────
async function syncHostToEsp() {
    const ip = document.getElementById('inputEspIp') ? document.getElementById('inputEspIp').value.trim() : '';
    const btn = document.getElementById('btnSyncHost');
    if (!ip) {
        alert("Masukkan IP ESP terlebih dahulu!");
        return;
    }

    if (!confirm(`Kirim host server '${SERVER_HOST}' langsung ke ESP (${ip})?\n\nAlat akan otomatis menyimpan host baru dan merestart dalam 1 detik.`)) {
        return;
    }

    if (btn) {
        btn.disabled = true;
        btn.innerHTML = `<i class="fa-solid fa-spinner fa-spin text-[11px]"></i> Mengirim...`;
    }

    logToConsole(`Mengirim sinkronisasi Host (${SERVER_HOST}) ke ESP di ${ip}...`);

    try {
        const fd = new FormData();
        fd.append('id', currentDeviceId);
        fd.append('ip', ip);
        fd.append('host', SERVER_HOST);

        const res = await fetch(`${BASE_URL}/admin/iot_save_config`, {
            method: 'POST',
            body: fd
        });
        const json = await res.json();
        alert(json.message);
        logToConsole(json.message, json.direct_push ? 'success' : 'warn');

        const hostSyncBox = document.getElementById('hostMismatchWarning');
        if (hostSyncBox) hostSyncBox.classList.add('hidden');

        logToConsole("Menunggu ESP restart dengan Host baru...", "info");
        setTimeout(() => {
            pingEspDevice(false);
        }, 3500);
    } catch (e) {
        alert("Gagal mengirim sinkronisasi host: " + e.message);
        logToConsole("Gagal mengirim konfigurasi host: " + e.message, 'error');
    } finally {
        if (btn) {
            btn.disabled = false;
            btn.innerHTML = `<i class="fa-solid fa-arrows-rotate text-[11px]"></i> Sinkronkan ke ESP`;
        }
    }
}

// ── Ganti Mode Operasional ESP (Scan Absen vs Regis Kartu) ───────────────────
function updateIotAppModeUI(mode) {
    const btnAbsen = document.getElementById('btnIotModeAbsen');
    const btnRegis = document.getElementById('btnIotModeRegis');
    if (btnAbsen) {
        btnAbsen.className = (mode !== 'regis')
            ? 'px-3 py-2 bg-emerald-600 text-white border-emerald-600 border font-semibold rounded-lg text-xs transition cursor-pointer inline-flex items-center justify-center gap-1.5 shadow-xs'
            : 'px-3 py-2 bg-slate-100 hover:bg-slate-200 dark:bg-slate-700 dark:hover:bg-slate-600 text-slate-700 dark:text-slate-200 border-slate-200 dark:border-slate-600 border font-semibold rounded-lg text-xs transition cursor-pointer inline-flex items-center justify-center gap-1.5 shadow-xs';
    }
    if (btnRegis) {
        btnRegis.className = (mode === 'regis')
            ? 'px-3 py-2 bg-amber-500 text-white border-amber-500 border font-semibold rounded-lg text-xs transition cursor-pointer inline-flex items-center justify-center gap-1.5 shadow-xs'
            : 'px-3 py-2 bg-slate-100 hover:bg-slate-200 dark:bg-slate-700 dark:hover:bg-slate-600 text-slate-700 dark:text-slate-200 border-slate-200 dark:border-slate-600 border font-semibold rounded-lg text-xs transition cursor-pointer inline-flex items-center justify-center gap-1.5 shadow-xs';
    }
}

async function requestAppMode(targetMode) {
    logToConsole(`Mengirim perintah ganti ke Mode ${targetMode === 'regis' ? 'Registrasi Kartu' : 'Scan Absensi'}...`);
    try {
        const res = await fetch(`${BASE_URL}/rfid/set_device_mode`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ mode: targetMode, device_id: currentDeviceId })
        });
        const json = await res.json();
        if (json.success) {
            updateIotAppModeUI(targetMode);
            logToConsole(json.message || `Mode berhasil diubah ke ${targetMode}`, 'success');
            await refreshDeviceState();
        } else {
            logToConsole(json.message || 'Gagal mengubah mode alat', 'error');
        }
    } catch (e) {
        logToConsole(`Error mengubah mode alat: ${e.message}`, 'error');
    }
}

// ── Switch Mode Remote ke ESP ────────────────────────────────────────────────
async function requestSwitchMode(targetMode, needConfirm = true) {
    const ip = document.getElementById('inputEspIp') ? document.getElementById('inputEspIp').value.trim() : '';

    if (needConfirm) {
        const msg = targetMode === 'ap' 
            ? `Aktifkan Mode Access Point (AP+STA) di mikrokontroler sekarang?\n\nAlat akan memancarkan hotspot 'ESP-ABSENSI-RFID' (192.168.4.1) selama 5 menit TANPA memutus Wi-Fi saat ini.`
            : `Tutup Hotspot AP dan kembalikan mikrokontroler ke Mode Client?`;
        if (!confirm(msg)) return;
    }

    logToConsole(`Mengirim perintah aktifkan Mode ${targetMode.toUpperCase()} ke ESP${ip ? ' (' + ip + ')' : ''}...`);

    try {
        const fd = new FormData();
        fd.append('ip', ip);
        fd.append('device_id', currentDeviceId);
        fd.append('mode', targetMode);

        const res = await fetch(`${BASE_URL}/admin/iot_switch_mode`, {
            method: 'POST',
            body: fd
        });
        const json = await res.json();
        alert(json.message);
        if (json.success) {
            if (targetMode === 'ap') sawApActiveInTab2 = false;
            switchIotMode(targetMode);
            logToConsole(json.message, 'success');
        } else {
            logToConsole(json.message, 'error');
        }
    } catch (e) {
        alert("Gagal mengirim perintah ganti mode ke server/ESP: " + e.message);
        logToConsole("Gagal mengirim perintah ganti mode ke ESP: " + e.message, 'error');
    }
}

// ── Refresh Status Perangkat dari Database ───────────────────────────────────
async function refreshDeviceState() {
    try {
        const res = await fetch(`${BASE_URL}/admin/iot_get_status?id=${currentDeviceId}`);
        const json = await res.json();
        if (json.success && json.device) {
            const dev = json.device;
            const idx = allDevices.findIndex(d => d.id == dev.id);
            if (idx >= 0) allDevices[idx] = dev;

            const elSeen = document.getElementById('labelLastSeen');
            if (elSeen) elSeen.textContent = dev.last_seen || '-';

            const labelScan = document.getElementById('labelLastScannedUid');
            if (labelScan && dev.last_scanned_uid) {
                labelScan.textContent = dev.last_scanned_uid;
            }

            const cleanIp = (dev.ip_address && dev.ip_address !== '-' && dev.ip_address !== '0.0.0.0') ? dev.ip_address : '';
            if (cleanIp) {
                const inputEspIp = document.getElementById('inputEspIp');
                const shouldSyncIp = inputEspIp && document.activeElement !== inputEspIp && (!inputEspIp.value || inputEspIp.value === '192.168.1.15' || (dev.iot_status === 'online' && inputEspIp.value !== cleanIp));
                if (shouldSyncIp) {
                    inputEspIp.value = cleanIp;
                    const hiddenIp = document.getElementById('formHiddenIp');
                    if (hiddenIp) hiddenIp.value = cleanIp;
                }
            }

            const secsAgo = (dev.seconds_ago !== undefined && dev.seconds_ago !== null) ? parseInt(dev.seconds_ago, 10) : 9999;
            const statusBadge = document.getElementById('clientStatusBadge');
            const statusDot = document.getElementById('clientStatusDot');
            const statusText = document.getElementById('clientStatusText');
            const latencyBadge = document.getElementById('clientLatencyBadge');
            const badgeTop = document.getElementById('badgeDeviceStatus');
            const dotTop = document.getElementById('dotDeviceStatus');
            const textTop = document.getElementById('textDeviceStatus');

            if (dev.iot_status === 'online' && secsAgo <= 90) {
                if (statusText && statusText.textContent !== 'CONNECTED' && statusText.textContent !== 'CONNECTED (CLOUD)') {
                    if (statusBadge) statusBadge.className = "inline-flex items-center gap-1.5 px-2.5 py-1 rounded-md text-xs font-bold bg-emerald-50 dark:bg-emerald-500/10 text-emerald-700 dark:text-emerald-400 border border-emerald-200 dark:border-emerald-500/20 shadow-xs max-w-full";
                    if (statusDot) statusDot.className = "w-2 h-2 rounded-full bg-emerald-500 animate-pulse shrink-0";
                    statusText.textContent = "CONNECTED (CLOUD)";
                    logToConsole(`ESP terhubung via Heartbeat Cloud (IP: ${cleanIp}, ${Math.max(0, secsAgo)}d lalu).`, 'success');
                }
                if (latencyBadge) {
                    latencyBadge.textContent = `Heartbeat ${Math.max(0, secsAgo)}d lalu`;
                    latencyBadge.className = "text-xs font-mono font-bold text-emerald-600 dark:text-emerald-400 break-words";
                }
                if (badgeTop) badgeTop.className = 'inline-flex items-center gap-1.5 px-2.5 py-1 rounded-md text-xs font-bold bg-emerald-50 dark:bg-emerald-500/10 text-emerald-700 dark:text-emerald-400 border border-emerald-200 dark:border-emerald-500/20';
                if (dotTop) dotTop.className = 'w-2 h-2 rounded-full bg-emerald-500 animate-pulse';
                if (textTop) textTop.textContent = 'ONLINE';

                const lcd1 = document.getElementById('lcdPreviewLine1');
                const lcd2 = document.getElementById('lcdPreviewLine2');
                if (lcd1 && lcd2 && !lcd1.textContent.includes('Connected!') && !lcd1.textContent.includes('Scan:')) {
                    if (dev.app_mode === 'regis') {
                        lcd1.innerHTML = `<span>MODE REGISTRASI</span><span class="text-[10px] text-amber-600 dark:text-amber-400 font-bold">REGIS</span>`;
                        lcd2.innerHTML = `<span>Scan Kartu Baru</span><span class="text-[10px] text-amber-500"><i class="fa-solid fa-id-card text-[10px]"></i></span>`;
                    } else {
                        lcd1.innerHTML = `<span>Sistem Absensi</span><span class="text-[10px] text-emerald-600 dark:text-emerald-400 font-bold">READY</span>`;
                        lcd2.innerHTML = `<span>IP: ${cleanIp || '-'}</span><span class="text-[10px] text-emerald-500"><i class="fa-solid fa-wifi text-[10px]"></i></span>`;
                    }
                }
                updateIotAppModeUI(dev.app_mode || 'absen');
            }

            if (currentActiveMode === 'ap') {
                if (dev.net_mode === 'ap_sta' || dev.net_mode === 'ap') {
                    if (!sawApActiveInTab2) {
                        sawApActiveInTab2 = true;
                        logToConsole(`Konfirmasi dari ESP: Hotspot AP+STA 'ESP-ABSENSI-RFID' aktif (WiFi Client tetap tersambung: ${cleanIp}).`, 'success');
                    }
                } else if (sawApActiveInTab2 && dev.iot_status === 'online' && dev.net_mode === 'client' && cleanIp && cleanIp !== '192.168.4.1') {
                    sawApActiveInTab2 = false;
                    logToConsole(`Hotspot AP telah ditutup & ESP berjalan di Mode Client (${cleanIp}).`, 'success');
                    switchIotMode('client');
                    const inputEspIp = document.getElementById('inputEspIp');
                    if (inputEspIp) inputEspIp.value = cleanIp;
                    pingEspDevice(true);
                }
            }
        }
    } catch (e) {
        console.error("Gagal refresh status background:", e);
    }
}

function copyToClipboard(text, btn) {
    navigator.clipboard.writeText(text).then(() => {
        const orig = btn.innerHTML;
        btn.innerHTML = '<i class="fa-solid fa-check text-emerald-600"></i>';
        setTimeout(() => { btn.innerHTML = orig; }, 2000);
    });
}

// ── Simulasi Animasi Scan Kartu pada LCD ──────────────────────────────────────
function testCardScanAnimation() {
    const lcd1 = document.getElementById('lcdPreviewLine1');
    const lcd2 = document.getElementById('lcdPreviewLine2');
    if (!lcd1 || !lcd2) return;

    logToConsole('Memulai pengujian pratinjau scan kartu pada LCD...');

    lcd1.innerHTML = `<span>Scan: A3F82C91</span><span class="text-[10px] text-emerald-600 dark:text-emerald-400 font-bold">READ</span>`;
    lcd2.innerHTML = `<span>Membaca Kartu...</span><span class="text-[10px] text-slate-400"><i class="fa-solid fa-spinner fa-spin text-[10px]"></i></span>`;

    setTimeout(() => {
        lcd1.innerHTML = `<span>Ahmad Fauzi</span><span class="text-[10px] text-emerald-600 dark:text-emerald-400 font-bold">HADIR</span>`;
        lcd2.innerHTML = `<span>06:45 WIB - Tepat</span><span class="text-[10px] text-emerald-600 dark:text-emerald-400"><i class="fa-solid fa-circle-check"></i></span>`;

        logToConsole('Simulasi presensi sukses: Ahmad Fauzi (Hadir Tepat Waktu - 06:45 WIB)', 'success');

        setTimeout(() => {
            const dev = allDevices.find(d => d.id == currentDeviceId);
            const secsAgo = (dev && dev.seconds_ago !== undefined && dev.seconds_ago !== null) ? parseInt(dev.seconds_ago, 10) : 9999;
            if (dev && dev.iot_status === 'online' && secsAgo <= 90) {
                if (dev.app_mode === 'regis') {
                    lcd1.innerHTML = `<span>MODE REGISTRASI</span><span class="text-[10px] text-amber-600 dark:text-amber-400 font-bold">REGIS</span>`;
                    lcd2.innerHTML = `<span>Tempel Krtu Baru</span><span class="text-[10px] text-amber-500"><i class="fa-solid fa-id-card"></i></span>`;
                } else {
                    lcd1.innerHTML = `<span>Sistem Absensi</span><span class="text-[10px] text-emerald-600 dark:text-emerald-400 font-bold">READY</span>`;
                    lcd2.innerHTML = `<span>Tempelkan Kartu</span><span class="text-[10px] text-emerald-500"><i class="fa-solid fa-wifi"></i></span>`;
                }
            } else {
                const ip = document.getElementById('inputEspIp').value.trim() || '192.168.1.15';
                lcd1.innerHTML = `<span>IP ESP (Client):</span><span class="text-[10px] text-slate-400 font-bold">STANDBY</span>`;
                lcd2.innerHTML = `<span>IP: ${ip}</span><span class="text-[10px] text-slate-400"><i class="fa-solid fa-wifi"></i></span>`;
            }
        }, 2500);
    }, 1200);
}

// ── Inisialisasi saat Halaman Selesai Dimuat ──────────────────────────────────
document.addEventListener('DOMContentLoaded', () => {
    const initIp = document.getElementById('inputEspIp') ? document.getElementById('inputEspIp').value.trim() : '';
    if (initIp) {
        pingEspDevice(true);
    }

    statusPollingInterval = setInterval(() => {
        refreshDeviceState();
    }, 5000);
});
</script>
