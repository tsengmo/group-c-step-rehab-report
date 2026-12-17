/* T11 踏階計數面板（共用邏輯）：遊戲頁抽屜、dashboard.html、C 組、toolkit 共用同一份。
   行為與原 dashboard.html 一致：MQTT topic t11/step，每 5 秒 {"steps":總次數,"gap":間隔秒}；
   模擬按鈕四肢（左手/右手/左腳/右腳）只在本頁顯示，收到真實 MQTT 後自動切回真實資料（真實資料無肢體欄位）。 */
(function (global) {
  'use strict';
  var TOPIC = 't11/step';
  var BROKER = 'wss://broker.emqx.io:8084/mqtt';

  function paceOf(gap) { return (gap && gap > 0) ? Math.round(60 / gap) : '--'; }

  var CSS = [
    '.sc-panel{font-size:15px;line-height:1.65;text-align:left}',
    '.sc-status{padding:10px 12px;border-radius:10px;font-weight:700;text-align:center;margin:0 0 12px}',
    '.sc-waiting{background:#fff3cd;color:#856404}',
    '.sc-normal{background:#d4edda;color:#155724}',
    '.sc-demo{background:#dbeafe;color:#1e40af}',
    '.sc-big{font-size:40px;font-weight:800;color:#2b6cb0;text-align:center;margin:4px 0 10px}',
    '.sc-rows{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(260px,100%),1fr));gap:2px 24px;background:rgba(127,127,127,.08);border-radius:12px;padding:12px 16px}',
    '.sc-rows div{padding:2px 0}',
    '.sc-sim{background:rgba(43,108,176,.10);border-left:4px solid #2b6cb0;border-radius:8px;padding:10px 14px;margin:12px 0;font-size:14px}',
    '.sc-sim-btns{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(150px,100%),1fr));gap:8px;margin:8px 0}',
    '.sc-sim button{background:#2b6cb0;color:#fff;border:none;padding:10px 12px;font-size:15px;font-weight:600;cursor:pointer;border-radius:8px;width:100%}',
    '.sc-sim button:hover{background:#2c5282}',
    '.sc-sim button:active{transform:scale(.98)}',
    '.sc-note{font-size:13.5px;opacity:.85;margin:10px 0}',
    '.sc-log{font-family:monospace;font-size:12.5px;max-height:160px;overflow-y:auto;background:#1a202c;color:#a0aec0;padding:10px;border-radius:8px;white-space:pre-wrap;word-break:break-word}'
  ].join('\n');

  function mount(el, opts) {
    opts = opts || {};
    if (!document.getElementById('sc-style')) {
      var st = document.createElement('style');
      st.id = 'sc-style'; st.textContent = CSS;
      document.head.appendChild(st);
    }
    el.innerHTML =
      '<div class="sc-panel" id="step-counter">' +
      '<div class="sc-status sc-waiting" data-sc="status">連線中...</div>' +
      '<div class="sc-big"><span data-sc="steps">--</span> 步</div>' +
      '<div class="sc-rows">' +
      '<div>總踏階次數：<strong data-sc="steps2">--</strong></div>' +
      '<div>上次踏階間隔（反應時間）：<strong data-sc="gap">--</strong> 秒</div>' +
      '<div>換算節奏：<strong data-sc="pace">--</strong> 步／分鐘（由間隔換算，間隔為 0 時不顯示）</div>' +
      '<div>最近一次肢體：<strong data-sc="side">--</strong>（真實資料無肢體欄位，肢體標示僅模擬示意）</div>' +
      '<div>最後更新時間：<span data-sc="lastTime">--</span></div>' +
      '</div>' +
      '<div class="sc-sim"><strong>模擬演示（非真實感測資料）：</strong><br>' +
      '<div class="sc-sim-btns">' +
      '<button type="button" data-sc="simLH">模擬左手</button>' +
      '<button type="button" data-sc="simRH">模擬右手</button>' +
      '<button type="button" data-sc="simLF">模擬左腳</button>' +
      '<button type="button" data-sc="simRF">模擬右腳</button>' +
      '</div>' +
      '<div>模擬只在本頁顯示，肢體標示亦僅為示意；收到真實 MQTT 訊息後自動切回真實資料（真實資料無肢體欄位）。</div></div>' +
      (opts.notes ?
        '<div class="sc-note"><strong>資料來源：</strong>MQTT Topic：<code>t11/step</code>，每 5 秒上傳一次，Payload：<code>{"steps": &lt;總次數&gt;, "gap": &lt;間隔秒數，1 位小數&gt;}</code>。' +
        '任一踏板讀值超過閾值（左 GPIO32、右 GPIO33，預設 2000）且距上次 &gt; 0.3 秒防抖即計數一次。' +
        '韌體 MQTT Broker 為公開 <code>broker.emqx.io:1883</code>，Wi-Fi 走三層配網（記憶上次網路 → 預設清單 → 熱點 <code>T11-Setup</code> 繁中配網頁），換 Wi-Fi 不用重燒。踏階高度與扶手須經物理治療或護理人員評估。</div>' : '') +
      '<div class="sc-log" data-sc="log">（尚無訊息）</div>' +
      '</div>';

    function q(name) { return el.querySelector('[data-sc="' + name + '"]'); }
    var lastSteps = null;

    function log(msg, tag) {
      var box = q('log');
      if (box.innerText === '（尚無訊息）') box.innerText = '';
      box.innerText = '[' + new Date().toLocaleTimeString() + '] [' + tag + '] ' + msg + '\n' + box.innerText;
    }
    function render(steps, gap, side) {
      q('steps').innerText = steps;
      q('steps2').innerText = steps;
      q('gap').innerText = gap;
      q('pace').innerText = paceOf(gap);
      q('side').innerText = side || '--';
      q('lastTime').innerText = new Date().toLocaleTimeString();
    }
    function setStatus(text, cls) {
      var box = q('status');
      box.className = 'sc-status ' + cls;
      box.innerText = text;
    }
    var LIMBS = { LH: '左手', RH: '右手', LF: '左腳', RF: '右腳' };
    function simStep(limb) {
      var name = LIMBS[limb] || limb;
      var steps = (lastSteps === null ? 0 : lastSteps) + 1;
      lastSteps = steps;
      var gap = (0.8 + Math.random() * 0.7).toFixed(1);
      render(steps, gap, name + '（模擬示意）');
      setStatus('模擬演示中：' + name + '（非真實資料）', 'sc-demo');
      log('模擬' + name + '，總次數 ' + steps + '，間隔 ' + gap + ' 秒', '模擬');
    }
    ['LH', 'RH', 'LF', 'RF'].forEach(function (limb) {
      q('sim' + limb).addEventListener('click', function () { simStep(limb); });
    });

    if (typeof global.mqtt === 'undefined') {
      setStatus('離線模式：MQTT 未載入，可用下方模擬演示', 'sc-waiting');
      log('MQTT 函式庫未載入（離線），模擬演示可用', '系統');
    } else {
      var client = global.mqtt.connect(BROKER);
      client.on('connect', function () {
        client.subscribe(TOPIC);
        setStatus('已連線，等待踏階上傳（每 5 秒）...', 'sc-waiting');
        log('已連線至 ' + BROKER + '，訂閱 ' + TOPIC, '系統');
      });
      client.on('message', function (topic, message) {
        if (message.toString().indexOf('WIFI_') === 0) return; // Wi-Fi 設定回覆，非踏階數據
        try {
          var data = JSON.parse(message.toString());
          if (data.steps === undefined) { log('收到無法解析的訊息：' + message.toString(), 'MQTT'); return; }
          lastSteps = data.steps;
          render(data.steps, data.gap !== undefined && data.gap !== null ? data.gap : '--', null);
          setStatus(data.steps > 0 ? '復健進行中（真實資料）' : '等待開始踏階...', 'sc-normal');
          log('t11/step ' + message.toString(), 'MQTT');
        } catch (e) {
          log('收到非 JSON 訊息：' + message.toString(), 'MQTT');
        }
      });
      client.on('error', function () { setStatus('MQTT 連線失敗，請檢查網路（模擬演示可用）', 'sc-waiting'); });
    }
    return { simStep: simStep, render: render };
  }

  global.StepCounter = { mount: mount, paceOf: paceOf, TOPIC: TOPIC };
  if (typeof module !== 'undefined' && module.exports) module.exports = global.StepCounter;
})(typeof window !== 'undefined' ? window : globalThis);
