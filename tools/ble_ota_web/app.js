(function () {
  'use strict';

  const OTA_SERVICE = '7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f00';
  const OTA_CONTROL = '7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f01';
  const OTA_DATA = '7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f02';
  const OTA_STATUS = '7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f03';

  const CMD = { GET_INFO: 0x01, START: 0x02, END: 0x03, ABORT: 0x04, GET_STATUS: 0x05, PROBE: 0x06 };
  const TYPE = { INFO: 0x81, ACK: 0x82, DONE: 0x83, ERROR: 0x84, STATUS: 0x85 };
  const ERR = { OK: 0, NOT_ARMED: 1, BAD_STATE: 2, BAD_FRAME: 3, TOO_LARGE: 4, FLASH_BEGIN: 5, FLASH_WRITE: 6, FLASH_FINISH: 7, OFFSET: 8, SIZE_MISMATCH: 9, VERIFY: 10, SET_BOOT: 11, NVS: 12, OVERFLOW: 13, INTERNAL: 14, TIMEOUT: 15 };
  const PROBE_SIZES = [510, 244, 128, 64, 32, 20];
  const ERROR_NAMES = ['OK', 'NOT_ARMED', 'BAD_STATE', 'BAD_FRAME', 'TOO_LARGE', 'FLASH_BEGIN', 'FLASH_WRITE', 'FLASH_FINISH', 'OFFSET', 'SIZE_MISMATCH', 'VERIFY', 'SET_BOOT', 'NVS', 'OVERFLOW', 'INTERNAL', 'TIMEOUT'];
  const STATE_NAMES = ['Idle', 'Ready (armed)', 'Receiving', 'Done', 'Error'];

  const $ = (id) => document.getElementById(id);
  const els = {
    supportBadge: $('supportBadge'), unsupportedBanner: $('unsupportedBanner'),
    connectBtn: $('connectBtn'), disconnectBtn: $('disconnectBtn'),
    connState: $('connState'), devState: $('devState'),
    fileBtn: $('fileBtn'), fileInput: $('fileInput'), fileState: $('fileState'), fileSize: $('fileSize'), fileHash: $('fileHash'),
    fastMode: $('fastMode'), probeState: $('probeState'),
    banner: $('banner'), phaseLabel: $('phaseLabel'), percentLabel: $('percentLabel'),
    progress: $('progress'), bytesLabel: $('bytesLabel'), rateLabel: $('rateLabel'), etaLabel: $('etaLabel'),
    uploadBtn: $('uploadBtn'), cancelBtn: $('cancelBtn'),
    clearLogBtn: $('clearLogBtn'), log: $('log')
  };

  class UiError extends Error {}
  class Cancelled extends UiError {
    constructor() { super('Upload cancelled.'); }
  }
  class DeviceError extends Error {
    constructor(code, received, where) {
      super(`Device error ${errorName(code)} (code ${code})` + (received !== undefined ? `, received ${received} B` : '') + (where ? ` [${where}]` : ''));
      this.code = code;
      this.received = received;
    }
  }

  let bleDevice = null;
  let disconnectListener = null;
  let connectionToken = 0;
  let fileSelectSeq = 0;
  let controlChar = null;
  let dataChar = null;
  let statusChar = null;
  let connected = false;

  let waiters = [];
  let changeWaiters = [];
  let latestStatus = null;

  let fastMode = false;
  let probing = false;
  let probePayload = 0;
  let probedMode = null;

  let fileBytes = null;
  let fileValid = false;
  let fileSha = '';
  let fileName = '';

  let uploading = false;
  let sessionCancelled = false;
  let phase = 'idle';
  let acked = 0;
  let nextOffset = 0;
  let uploadTotal = 0;
  let chunkSize = 0;
  let windowBytes = 0;
  let uploadError = null;
  let doneReceived = false;
  let resultOk = false;
  let aborting = false;
  let lastProgressDraw = 0;
  let lastAckSeen = 0;

  function errorName(code) {
    return ERROR_NAMES[code] || `UNKNOWN_${code}`;
  }

  function stateName(state) {
    return STATE_NAMES[state] || `UNKNOWN_${state}`;
  }

  function slotName(slot) {
    return slot === 0 ? 'A (ota_0)' : slot === 1 ? 'B (ota_1)' : `?${slot}`;
  }

  function formatBytes(n) {
    if (n < 1024) return `${n} B`;
    if (n < 1024 * 1024) return `${(n / 1024).toFixed(1)} KiB`;
    return `${(n / (1024 * 1024)).toFixed(2)} MiB`;
  }

  function formatDuration(sec) {
    if (!isFinite(sec) || sec < 0) return '—';
    if (sec < 1) return '<1 s';
    if (sec < 60) return `${Math.ceil(sec)} s`;
    return `${Math.floor(sec / 60)} min ${Math.ceil(sec % 60)} s`;
  }

  function hex(bytes) {
    let s = '';
    for (let i = 0; i < bytes.length && i < 32; i++) s += bytes[i].toString(16).padStart(2, '0');
    return s;
  }

  function logLine(level, text) {
    const now = new Date();
    const ts = [now.getHours(), now.getMinutes(), now.getSeconds()].map((v) => String(v).padStart(2, '0')).join(':');
    const line = document.createElement('div');
    line.className = `line ${level || ''}`;
    line.textContent = `[${ts}] ${text}`;
    els.log.appendChild(line);
    while (els.log.childElementCount > 300) els.log.removeChild(els.log.firstChild);
    els.log.scrollTop = els.log.scrollHeight;
  }

  function showBanner(kind, text) {
    if (!text) {
      els.banner.className = 'banner hidden';
      els.banner.textContent = '';
      return;
    }
    els.banner.className = `banner ${kind || ''}`;
    els.banner.textContent = text;
  }

  function currentChunk() {
    return probePayload > 6 ? Math.min(504, probePayload - 6) : 0;
  }

  function renderProgress() {
    const total = uploadTotal || (fileValid && fileBytes ? fileBytes.length : 0);
    const sent = uploading || phase === 'done' ? nextOffset : 0;
    const percent = total > 0 ? Math.min(100, Math.floor((sent / total) * 100)) : 0;
    if (phase === 'done') {
      els.percentLabel.textContent = '100%';
      els.progress.value = 100;
      els.progress.className = 'done';
    } else {
      els.percentLabel.textContent = `${percent}%`;
      els.progress.value = percent;
      els.progress.className = (phase === 'error' || phase === 'failed') ? 'error' : '';
    }
    els.bytesLabel.textContent = total > 0 ? `${sent} / ${total} B` : '0 / 0 B';
  }

  const PHASE_TEXT = {
    idle: 'Waiting for a device', waiting: 'Waiting for device to be armed', starting: 'Starting…',
    receiving: 'Receiving firmware', finalizing: 'Finalizing — waiting for final ACK', done: 'Done — device is restarting',
    cancelling: 'Cancelling…', failed: 'Upload failed'
  };

  function render() {
    const busy = uploading || probing || aborting;
    const unsupported = !navigator.bluetooth || !window.isSecureContext;

    els.supportBadge.textContent = unsupported ? 'Web Bluetooth unavailable' : 'Web Bluetooth ready';
    els.supportBadge.className = `badge ${unsupported ? 'bad' : 'ok'}`;

    els.connectBtn.disabled = unsupported || busy || connected;
    els.disconnectBtn.disabled = !connected || busy;
    els.fileInput.disabled = uploading;
    els.fileBtn.classList.toggle('disabled', uploading);
    els.fastMode.disabled = !connected || busy;
    els.uploadBtn.disabled = unsupported || !connected || busy || !fileValid || probePayload < 8;
    // END 之后设备可能已切槽或正在重启，取消不再有意义，也可能误导用户以为更新未生效。
    els.cancelBtn.disabled = !uploading || phase === 'finalizing';

    els.connState.textContent = connected ? `Connected · ${bleDevice && bleDevice.name ? bleDevice.name : 'Exlink'}` : 'Disconnected';
    els.connState.className = connected ? 'ok' : '';
    if (uploading) {
      els.devState.textContent = PHASE_TEXT[phase] || phase;
    } else if (phase === 'done') {
      els.devState.textContent = 'Upload complete · restarting';
    } else if (latestStatus) {
      const st = `State ${latestStatus.state} · ${stateName(latestStatus.state)}` + (latestStatus.lastError ? ` · last error ${errorName(latestStatus.lastError)}` : '');
      els.devState.textContent = st;
    } else {
      els.devState.textContent = '—';
    }

    if (!fileBytes) {
      els.fileState.textContent = 'No file selected';
      els.fileState.className = '';
      els.fileSize.textContent = '—';
      els.fileHash.textContent = '—';
    } else {
      els.fileState.textContent = fileValid ? `${fileName} · valid image header` : `${fileName} · invalid image`;
      els.fileState.className = fileValid ? 'ok' : 'bad';
      els.fileSize.textContent = `${fileBytes.length} B (${formatBytes(fileBytes.length)})`;
      els.fileHash.textContent = fileSha || '—';
    }

    if (probing) {
      els.probeState.textContent = `Probing ${fastMode ? 'write without response' : 'write with response'}…`;
    } else if (probePayload > 0) {
      const c = currentChunk();
      els.probeState.textContent = `Probed write payload ${probePayload} B (${probedMode ? 'no-response' : 'with-response'}) → data chunk ${c} B` + (c < 100 ? ' · slow link warning' : '');
      els.probeState.className = c < 100 ? 'warn' : 'muted';
    } else {
      els.probeState.textContent = connected ? 'Not probed' : 'Connect to probe this browser\'s write limit.';
      els.probeState.className = 'muted';
    }

    els.phaseLabel.textContent = PHASE_TEXT[phase] || phase;
    renderProgress();
  }

  function parseStatusFrame(frame) {
    if (!frame || frame.length < 4 || frame[0] !== 0x4F) return null;
    const type = frame[1];
    const code = frame[2];
    const plen = frame[3];
    if (frame.length !== 4 + plen) return null;
    const dv = new DataView(frame.buffer, frame.byteOffset, frame.byteLength);
    switch (type) {
      case TYPE.INFO:
        if (plen !== 10 || code !== 0) return null;
        return {
          type, code, proto: frame[4], runningSlot: frame[5],
          maxChunk: dv.getUint16(6, true), windowBytes: dv.getUint16(8, true), maxImageSize: dv.getUint32(10, true)
        };
      case TYPE.ACK:
      case TYPE.DONE:
      case TYPE.ERROR:
        if (plen !== 4) return null;
        return { type, code, received: dv.getUint32(4, true) };
      case TYPE.STATUS:
        if (plen !== 10 && plen !== 12) return null;
        return {
          type, code, state: frame[4], lastError: frame[5], received: dv.getUint32(6, true), total: dv.getUint32(10, true),
          echoedLen: plen === 12 ? dv.getUint16(14, true) : null
        };
      default:
        return null;
    }
  }

  function expectNotification(predicate, timeoutMs, label) {
    let settled = false;
    let waiter = null;
    let resolveFn;
    let rejectFn;
    const promise = new Promise((resolve, reject) => { resolveFn = resolve; rejectFn = reject; });
    waiter = {
      predicate, label,
      resolve(msg) {
        if (settled) return;
        settled = true;
        clearTimeout(waiter.timer);
        waiters = waiters.filter((w) => w !== waiter);
        resolveFn(msg);
      },
      reject(err) {
        if (settled) return;
        settled = true;
        clearTimeout(waiter.timer);
        waiters = waiters.filter((w) => w !== waiter);
        rejectFn(err);
      },
      cancel() {
        // 放弃等待时 resolve(null)，避免留下未处理的拒绝。
        waiter.resolve(null);
      }
    };
    waiter.timer = setTimeout(() => waiter.reject(new UiError(`${label} timed out after ${timeoutMs} ms`)), timeoutMs);
    waiters.push(waiter);
    return { promise, cancel: () => waiter.cancel() };
  }

  function rejectAllWaiters(message) {
    for (const w of [...waiters]) w.reject(new UiError(message));
  }

  function signalChange() {
    for (const w of [...changeWaiters]) {
      clearTimeout(w.timer);
      changeWaiters = changeWaiters.filter((x) => x !== w);
      w.resolve();
    }
  }

  function waitChange(timeoutMs, label) {
    return new Promise((resolve, reject) => {
      const w = { resolve, timer: null };
      w.timer = setTimeout(() => {
        changeWaiters = changeWaiters.filter((x) => x !== w);
        reject(new UiError(`${label} timed out after ${timeoutMs} ms`));
      }, timeoutMs);
      changeWaiters.push(w);
    });
  }

  function withTimeout(promise, ms, label) {
    return new Promise((resolve, reject) => {
      let done = false;
      const timer = setTimeout(() => {
        if (done) return;
        done = true;
        reject(new UiError(`${label} timed out after ${ms} ms`));
      }, ms);
      Promise.resolve(promise).then((v) => {
        if (done) return;
        done = true;
        clearTimeout(timer);
        resolve(v);
      }, (e) => {
        if (done) return;
        done = true;
        clearTimeout(timer);
        reject(e);
      });
    });
  }

  function writeCharacteristic(char, bytes, withResponse, timeoutMs) {
    if (!char) return Promise.reject(new UiError('GATT characteristic is not available (disconnected).'));
    let op;
    if (withResponse) {
      if (typeof char.writeValueWithResponse === 'function') op = char.writeValueWithResponse(bytes);
      else if (typeof char.writeValue === 'function') op = char.writeValue(bytes);
      else return Promise.reject(new UiError('Browser has no GATT write-with-response API.'));
    } else {
      if (typeof char.writeValueWithoutResponse !== 'function') {
        return Promise.reject(new UiError('Browser does not support writeValueWithoutResponse.'));
      }
      op = char.writeValueWithoutResponse(bytes);
    }
    return withTimeout(op, timeoutMs, withResponse ? 'GATT write (with response)' : 'GATT write (without response)');
  }

  async function sendControlWithExpect(bytes, predicate, timeoutMs, label) {
    const exp = expectNotification(predicate, timeoutMs, label);
    try {
      await writeCharacteristic(controlChar, bytes, true, 5000);
    } catch (err) {
      exp.cancel();
      throw new UiError(`BLE write failed (${label}): ${err.message || err}`);
    }
    const msg = await exp.promise;
    if (!msg) throw new UiError(`${label} was cancelled.`);
    return msg;
  }

  function onNotify(event) {
    try {
      const char = event && event.target ? event.target : statusChar;
      if (!char || !char.value) return;
      const dv = char.value;
      const frame = new Uint8Array(dv.buffer, dv.byteOffset, dv.byteLength);
      const msg = parseStatusFrame(frame);
      if (!msg) {
        logLine('warn', `Ignored malformed status frame (${frame.length} B: ${hex(frame)})`);
        return;
      }
      if (msg.type === TYPE.STATUS) latestStatus = msg;
      if (msg.type === TYPE.INFO) {
        logLine('info', `INFO proto=${msg.proto} slot=${msg.runningSlot} maxChunk=${msg.maxChunk} window=${msg.windowBytes} maxImage=${msg.maxImageSize}`);
      }
      if (msg.type === TYPE.ACK) {
        if (uploading) {
          acked = Math.max(acked, msg.received);
          if (msg.received - lastAckSeen >= 4096 || msg.received === uploadTotal) {
            lastAckSeen = msg.received;
            logLine('info', `ACK ${msg.received} / ${uploadTotal || '?'} B`);
          }
        }
      }
      if (msg.type === TYPE.ERROR) {
        if (uploading && (phase === 'receiving' || phase === 'finalizing')) uploadError = msg;
        logLine('err', `Device ERROR ${errorName(msg.code)} (code ${msg.code}), received ${msg.received} B`);
      }
      if (msg.type === TYPE.DONE) {
        doneReceived = true;
      }
      for (const w of [...waiters]) {
        if (w.predicate(msg)) w.resolve(msg);
      }
      signalChange();
      render();
    } catch (err) {
      logLine('err', `Status handler failed: ${err.message || err}`);
    }
  }

  async function refreshStatus() {
    if (!connected) return null;
    try {
      const msg = await sendControlWithExpect(new Uint8Array([0x4F, CMD.GET_STATUS]), (m) => m.type === TYPE.STATUS, 2000, 'GET_STATUS');
      latestStatus = msg;
      logLine('info', `Device status: state=${stateName(msg.state)} (${msg.state}), received=${msg.received}, total=${msg.total}, lastError=${errorName(msg.lastError)}`);
      render();
      return msg;
    } catch (err) {
      logLine('warn', `GET_STATUS failed: ${err.message || err}`);
      return null;
    }
  }

  async function probeNow() {
    if (!connected || !controlChar) return 0;
    if (probing) return probePayload;
    if (uploading) return probePayload;
    probing = true;
    probePayload = 0;
    probedMode = null;
    const modeFast = fastMode;
    const modeLabel = modeFast ? 'no-response' : 'with-response';
    logLine('info', `Probing ${modeLabel} write limit…`);
    render();
    let best = 0;
    try {
      for (const totalSize of PROBE_SIZES) {
        if (!connected || uploading) break;
        const frame = new Uint8Array(totalSize);
        frame[0] = 0x4F;
        frame[1] = CMD.PROBE;
        // 必须回显本次发送长度：写入可能被按 MTU 静默截断，未截断的短帧同样会得到 OK。
        const exp = expectNotification((m) => m.type === TYPE.STATUS && m.code === 0 && m.echoedLen === totalSize, 1800, `PROBE ${totalSize} B`);
        try {
          await writeCharacteristic(controlChar, frame, !modeFast, modeFast ? 1500 : 2500);
          const msg = await exp.promise;
          if (msg && msg.type === TYPE.STATUS && msg.code === 0 && msg.echoedLen === totalSize) {
            best = totalSize;
            logLine('ok', `PROBE ${totalSize} B (${modeLabel}) succeeded`);
            break;
          }
        } catch (err) {
          exp.cancel();
          let detail = err.message || err;
          if (err instanceof Cancelled) detail = 'timeout or truncated frame';
          logLine('warn', `PROBE ${totalSize} B (${modeLabel}) failed: ${detail}`);
        }
      }
    } finally {
      probing = false;
      probePayload = best;
      probedMode = best > 0 ? modeFast : null;
      if (best > 0) {
        logLine('info', `Write payload limit ${best} B → data chunk ${currentChunk()} B`);
      } else if (connected) {
        logLine('err', 'PROBE failed for every frame size; upload stays disabled.');
      }
      render();
    }
    return best;
  }

  function cleanupConnection() {
    connectionToken++;
    if (bleDevice && disconnectListener) {
      try { bleDevice.removeEventListener('gattserverdisconnected', disconnectListener); } catch (err) { /* ignore */ }
    }
    disconnectListener = null;
    bleDevice = null;
    if (statusChar) {
      try { statusChar.removeEventListener('characteristicvaluechanged', onNotify); } catch (err) { /* ignore */ }
    }
    connected = false;
    controlChar = null;
    dataChar = null;
    statusChar = null;
    latestStatus = null;
    probePayload = 0;
    probedMode = null;
    rejectAllWaiters('Device disconnected.');
    signalChange();
    render();
  }

  function onDisconnected(token) {
    if (token !== connectionToken) return;
    const activeFailure = uploading && !doneReceived && !resultOk;
    const wasDone = doneReceived || resultOk;
    cleanupConnection();
    if (activeFailure) logLine('err', 'Device disconnected during upload.');
    else if (wasDone) logLine('info', 'Device disconnected (restarting after successful upload).');
    else logLine('info', 'Device disconnected.');
  }

  async function connectDevice() {
    if (connected || uploading || probing) return;
    if (!navigator.bluetooth || !window.isSecureContext) { render(); return; }
    resultOk = false;
    doneReceived = false;
    phase = 'idle';
    showBanner('', '');
    render();
    try {
      const device = await navigator.bluetooth.requestDevice({
        filters: [{ services: [OTA_SERVICE] }],
        optionalServices: [OTA_SERVICE]
      });
      bleDevice = device;
      const token = ++connectionToken;
      disconnectListener = () => onDisconnected(token);
      device.addEventListener('gattserverdisconnected', disconnectListener);
      logLine('info', `Connecting to ${device.name || 'BLE device'}…`);
      const server = await device.gatt.connect();
      const service = await server.getPrimaryService(OTA_SERVICE);
      controlChar = await service.getCharacteristic(OTA_CONTROL);
      dataChar = await service.getCharacteristic(OTA_DATA);
      statusChar = await service.getCharacteristic(OTA_STATUS);
      await statusChar.startNotifications();
      statusChar.addEventListener('characteristicvaluechanged', onNotify);
      connected = true;
      logLine('ok', `Connected to ${device.name || 'device'}; status notifications enabled.`);
      render();
      await refreshStatus();
      if (connected) await probeNow();
    } catch (err) {
      logLine('err', `Connect failed: ${err.message || err}`);
      if (bleDevice) {
        try { if (bleDevice.gatt && bleDevice.gatt.connected) bleDevice.gatt.disconnect(); } catch (e) { /* ignore */ }
      }
      cleanupConnection();
    }
  }

  function disconnectDevice() {
    if (!bleDevice || uploading || probing) return;
    try {
      if (bleDevice.gatt && bleDevice.gatt.connected) bleDevice.gatt.disconnect();
    } catch (err) {
      logLine('warn', `Disconnect failed: ${err.message || err}`);
    }
  }

  async function selectFile(file) {
    if (!file) return;
    const seq = ++fileSelectSeq;
    fileBytes = null;
    fileValid = false;
    fileSha = '';
    fileName = file.name || 'firmware.bin';
    render();
    try {
      const buffer = await file.arrayBuffer();
      if (seq !== fileSelectSeq) return;
      const bytes = new Uint8Array(buffer);
      const isImage = bytes.length > 0 && bytes[0] === 0xE9;
      let sha = '';
      try {
        if (window.crypto && crypto.subtle) {
          const digest = await crypto.subtle.digest('SHA-256', buffer);
          if (seq !== fileSelectSeq) return;
          sha = Array.from(new Uint8Array(digest)).map((b) => b.toString(16).padStart(2, '0')).join('');
        }
      } catch (err) {
        logLine('warn', `SHA-256 unavailable: ${err.message || err}`);
      }
      if (seq !== fileSelectSeq) return;
      fileBytes = bytes;
      fileSha = sha;
      fileValid = isImage;
      if (!isImage) {
        logLine('err', `${fileName}: not an ESP32 app image (first byte must be 0xE9).`);
        fileBytes = null;
        fileValid = false;
      } else {
        logLine('info', `Selected ${fileName}: ${bytes.length} B (${formatBytes(bytes.length)})`);
        if (sha) logLine('info', `SHA-256 ${sha}`);
      }
    } catch (err) {
      if (seq !== fileSelectSeq) return;
      logLine('err', `Failed to read file: ${err.message || err}`);
    }
    if (seq === fileSelectSeq) render();
  }

  function checkAbort() {
    if (sessionCancelled) throw new Cancelled();
    if (!connected) throw new UiError('Device disconnected.');
  }

  async function sleepCancel(ms) {
    const end = performance.now() + ms;
    while (performance.now() < end) {
      checkAbort();
      const waitMs = Math.min(100, Math.max(1, end - performance.now()));
      await new Promise((resolve) => setTimeout(resolve, waitMs));
      checkAbort();
    }
  }

  async function sendGetInfo() {
    const msg = await sendControlWithExpect(new Uint8Array([0x4F, CMD.GET_INFO]), (m) => m.type === TYPE.INFO || m.type === TYPE.ERROR, 2000, 'GET_INFO');
    if (msg.type === TYPE.INFO) return { kind: 'info', info: msg };
    return { kind: 'error', code: msg.code, received: msg.received };
  }

  async function sendAbortBestEffort() {
    if (!connected || !controlChar || aborting) return;
    aborting = true;
    try {
      const msg = await sendControlWithExpect(new Uint8Array([0x4F, CMD.ABORT]), (m) => m.type === TYPE.STATUS || m.type === TYPE.ERROR, 1500, 'ABORT');
      logLine('info', `ABORT acknowledged (${msg.type === TYPE.STATUS ? 'STATUS' : errorName(msg.code)})`);
    } catch (err) {
      logLine('warn', `ABORT not acknowledged: ${err.message || err}`);
    } finally {
      aborting = false;
      render();
    }
  }

  async function runUpload() {
    const firmware = fileBytes;
    const total = firmware.length;
    if (!firmware || !total || firmware[0] !== 0xE9) throw new UiError('Firmware file is not a valid ESP32 app image.');
    if (probePayload < 8) throw new UiError('Write probe result is unavailable; reconnect or re-probe before uploading.');

    phase = 'waiting';
    showBanner('info', 'Waiting for the device to be armed. On Exlink: Settings → OTA Upgrade → Start Update.');
    logLine('info', 'Polling GET_INFO until the device is armed (120 s window)…');
    render();
    let info = null;
    const armStarted = performance.now();
    let waitLogged = false;
    while (!info) {
      checkAbort();
      const msg = await sendGetInfo();
      checkAbort();
      if (msg.kind === 'info') { info = msg.info; break; }
      if (msg.code === ERR.NOT_ARMED) {
        if (!waitLogged) { waitLogged = true; logLine('info', 'Device is not armed yet; waiting for Start Update on the device.'); }
        if (performance.now() - armStarted > 130000) {
          throw new UiError('Device was not armed within 2 minutes. Click Start Update on Exlink and try again.');
        }
        await sleepCancel(1000);
        continue;
      }
      throw new DeviceError(msg.code, msg.received, 'GET_INFO');
    }

    logLine('info', `INFO proto=${info.proto} slot=${slotName(info.runningSlot)} maxChunk=${info.maxChunk} window=${info.windowBytes} maxImage=${info.maxImageSize}`);
    if (info.proto !== 1) throw new UiError(`Unsupported OTA protocol version ${info.proto}.`);
    if (total > info.maxImageSize) throw new UiError(`Firmware is ${total} B, but the OTA slot limit is ${info.maxImageSize} B.`);
    if (!info.maxChunk || !info.windowBytes) throw new UiError('Device reported invalid flow-control limits.');
    chunkSize = Math.min(info.maxChunk, probePayload - 6);
    if (chunkSize < 1) throw new UiError('Probed write payload is too small to carry firmware data.');
    uploadTotal = total;
    windowBytes = info.windowBytes;
    acked = 0;
    nextOffset = 0;
    uploadError = null;
    doneReceived = false;
    lastAckSeen = 0;
    logLine('info', `Uploading ${total} B in ${chunkSize} B data chunks, window ${windowBytes} B, mode ${fastMode ? 'write without response' : 'write with response'}.`);

    await sleepCancel(0);
    checkAbort();
    phase = 'starting';
    showBanner('info', 'Starting OTA session…');
    render();
    const startFrame = new Uint8Array(6);
    startFrame[0] = 0x4F;
    startFrame[1] = CMD.START;
    new DataView(startFrame.buffer).setUint32(2, total, true);
    const startResp = await sendControlWithExpect(startFrame, (m) => (m.type === TYPE.ACK && m.received === 0) || m.type === TYPE.ERROR, 15000, 'START');
    if (startResp.type === TYPE.ERROR) throw new DeviceError(startResp.code, startResp.received, 'START');
    uploadError = null;

    phase = 'receiving';
    showBanner('info', 'Receiving firmware — keep the device powered and in BLE range.');
    logLine('ok', 'START accepted (ACK 0). Receiving data…');
    render();
    const transferStart = performance.now();
    while (nextOffset < total) {
      checkAbort();
      if (uploadError) throw new DeviceError(uploadError.code, uploadError.received, 'DATA');
      while (nextOffset >= acked + windowBytes) {
        checkAbort();
        if (uploadError) throw new DeviceError(uploadError.code, uploadError.received, 'DATA');
        await waitChange(20000, 'waiting for device ACK');
        checkAbort();
      }
      const n = Math.min(chunkSize, total - nextOffset);
      const frame = new Uint8Array(6 + n);
      const dv = new DataView(frame.buffer);
      dv.setUint32(0, nextOffset, true);
      dv.setUint16(4, n, true);
      frame.set(firmware.subarray(nextOffset, nextOffset + n), 6);
      try {
        await writeCharacteristic(dataChar, frame, !fastMode, fastMode ? 5000 : 15000);
      } catch (err) {
        if (sessionCancelled) throw new Cancelled();
        if (!connected) throw new UiError('Device disconnected during upload.');
        throw new UiError(`Data write failed at offset ${nextOffset}: ${err.message || err}`);
      }
      nextOffset += n;
      if (sessionCancelled) throw new Cancelled();
      if (uploadError) throw new DeviceError(uploadError.code, uploadError.received, 'DATA');
      const now = performance.now();
      if (now - lastProgressDraw >= 80 || nextOffset >= total) {
        lastProgressDraw = now;
        if (now > transferStart) {
          const elapsed = (now - transferStart) / 1000;
          const rate = nextOffset / elapsed;
          els.rateLabel.textContent = `${formatBytes(rate)}/s`;
          els.etaLabel.textContent = `ETA ${formatDuration((total - nextOffset) / rate)}`;
        }
        render();
      }
    }

    phase = 'finalizing';
    showBanner('info', 'All bytes sent. Waiting for the device to flush data to flash…');
    logLine('info', `Sent ${total} B; waiting for final ACK.`);
    render();
    while (acked < total) {
      checkAbort();
      if (uploadError) throw new DeviceError(uploadError.code, uploadError.received, 'DATA');
      await waitChange(20000, 'waiting for final device ACK');
      checkAbort();
    }
    logLine('ok', `Final ACK received: ${acked} B written to flash. Sending END.`);

    const endFrame = new Uint8Array([0x4F, CMD.END]);
    const exp = expectNotification((m) => m.type === TYPE.DONE || m.type === TYPE.ERROR, 60000, 'END');
    try {
      await writeCharacteristic(controlChar, endFrame, true, 5000);
    } catch (err) {
      exp.cancel();
      throw new UiError(`BLE write failed (END): ${err.message || err}`);
    }
    const done = await exp.promise;
    if (!done) throw new UiError('END was cancelled.');
    if (done.type === TYPE.ERROR) throw new DeviceError(done.code, done.received, 'END');
    if (done.received !== total) throw new UiError(`Device reported DONE(${done.received}) but expected ${total} B.`);

    resultOk = true;
    doneReceived = true;
    phase = 'done';
    els.progress.value = 100;
    els.rateLabel.textContent = '';
    els.etaLabel.textContent = '';
    nextOffset = total;
    showBanner('success', 'Upload complete. Device is restarting — wait for boot and verify the firmware version.');
    logLine('ok', `Upload complete: DONE(${done.received}). Device is restarting.`);
    render();
  }

  async function onUploadClick() {
    if (uploading || probing || !connected || !fileValid || !fileBytes) return;
    if (probedMode !== fastMode || probePayload < 8) {
      await probeNow();
      if (!connected || probePayload < 8) return;
    }
    uploading = true;
    sessionCancelled = false;
    resultOk = false;
    doneReceived = false;
    uploadError = null;
    aborting = false;
    acked = 0;
    nextOffset = 0;
    uploadTotal = fileBytes.length;
    phase = 'waiting';
    lastProgressDraw = 0;
    els.rateLabel.textContent = '';
    els.etaLabel.textContent = '';
    showBanner('info', 'Preparing upload…');
    render();
    let failure = null;
    try {
      await runUpload();
    } catch (err) {
      failure = err;
    }
    try {
      if (failure) {
        if (phase !== 'done') phase = 'failed';
        if (failure instanceof Cancelled || sessionCancelled) {
          if (!resultOk) {
            showBanner('warn', 'Upload cancelled.');
            logLine('warn', 'Upload cancelled by user.');
          }
        } else {
          const msg = failure instanceof DeviceError ? failure.message : `Upload failed: ${failure.message || failure}`;
          showBanner('error', msg);
          logLine('err', msg);
        }
        if (connected && controlChar) await sendAbortBestEffort();
      }
    } finally {
      uploading = false;
      signalChange();
      render();
    }
  }

  function onCancelClick() {
    if (!uploading || phase === 'finalizing') return;
    sessionCancelled = true;
    phase = 'cancelling';
    logLine('warn', 'Cancel requested; aborting transfer…');
    showBanner('warn', 'Cancelling upload…');
    rejectAllWaiters('Upload cancelled by user.');
    signalChange();
    render();
  }

  els.connectBtn.addEventListener('click', connectDevice);
  els.disconnectBtn.addEventListener('click', disconnectDevice);
  els.fileInput.addEventListener('change', (ev) => {
    const file = ev.target.files && ev.target.files[0];
    selectFile(file);
  });
  els.fastMode.addEventListener('change', async () => {
    fastMode = els.fastMode.checked;
    render();
    if (connected && !uploading && !probing) await probeNow();
  });
  els.uploadBtn.addEventListener('click', onUploadClick);
  els.cancelBtn.addEventListener('click', onCancelClick);
  els.clearLogBtn.addEventListener('click', () => { els.log.textContent = ''; });

  window.addEventListener('beforeunload', () => {
    if (bleDevice && bleDevice.gatt && bleDevice.gatt.connected) {
      try { bleDevice.gatt.disconnect(); } catch (err) { /* ignore */ }
    }
  });

  function init() {
    const bt = navigator.bluetooth;
    if (!bt) {
      els.unsupportedBanner.textContent = 'Web Bluetooth is not available in this browser. Use desktop Chrome or Edge on Windows, macOS or Linux with a working Bluetooth Low Energy adapter.';
      els.unsupportedBanner.classList.remove('hidden');
    } else if (!window.isSecureContext) {
      els.unsupportedBanner.textContent = 'Web Bluetooth requires a secure context. Serve this folder over HTTPS, or open it from http://localhost (for example: python -m http.server 8000 --directory tools/ble_ota_web).';
      els.unsupportedBanner.classList.remove('hidden');
    }
    render();
  }

  init();
})();
