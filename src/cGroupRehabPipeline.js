/**
 * Capstone C組：T11（踏階／四肢壓力復健遊戲）＋ T13（統計分析與白話成效報告）
 * 對應硬體：
 * - T11踏階復健遊戲.ino（topic: t11/step）
 * - firmware/ESP32_LimbFit.ino（topics: DL/limbfit/force, DL/limbfit/event, DL/limbfit/status）
 * 倫理規範：嚴守非診斷原則，僅提供趨勢說明與復健參與度佐證，須由護理師／社工／物理治療師審閱。
 */

export const C_GROUP_DISCLAIMER =
  '本成效報告為運動數據統計與 AI 白話轉譯草稿，僅供復健追蹤與評鑑佐證參考，不構成醫療診斷；須由專業人員審閱確認。';

function mean(arr) {
  return arr.reduce((a, b) => a + b, 0) / Math.max(1, arr.length);
}

function sd(arr, m) {
  return Math.sqrt(arr.reduce((s, x) => s + (x - m) ** 2, 0) / Math.max(1, arr.length - 1));
}

/**
 * 彙整單次復健遊戲數據（四肢力量平衡度＋踏階反應時間）
 */
export function analyzeRehabSession({ caseId, forceSamples = [], stepEvents = [], limbEvents = [] }) {
  const avgLH = mean(forceSamples.map((f) => f.LH));
  const avgRH = mean(forceSamples.map((f) => f.RH));
  const avgLF = mean(forceSamples.map((f) => f.LF));
  const avgRF = mean(forceSamples.map((f) => f.RF));

  const handBalance = avgLH + avgRH > 0 ? Math.round((Math.min(avgLH, avgRH) / Math.max(avgLH, avgRH)) * 100) : 100;
  const footBalance = avgLF + avgRF > 0 ? Math.round((Math.min(avgLF, avgRF) / Math.max(avgLF, avgRF)) * 100) : 100;

  const totalSteps = stepEvents.length > 0 ? stepEvents[stepEvents.length - 1].steps : 0;
  const avgGapSec = stepEvents.length > 0 ? Number(mean(stepEvents.map((s) => s.gap)).toFixed(2)) : 0;

  return {
    caseId,
    totalSteps,
    avgReactionGapSec: avgGapSec,
    limbAvgPercent: {
      LH: Number(avgLH.toFixed(1)),
      RH: Number(avgRH.toFixed(1)),
      LF: Number(avgLF.toFixed(1)),
      RF: Number(avgRF.toFixed(1))
    },
    balanceScore: {
      upperLimbSymmetryPct: handBalance,
      lowerLimbSymmetryPct: footBalance
    },
    peakThresholdEvents: limbEvents
  };
}

/**
 * 前後測統計分析並產出給家屬與評鑑委員的白話成效報告（T13）
 */
export function generateCGroupPlainReport({ caseId, weeklyPreSteps, weeklyPostSteps, sessionSummary }) {
  const preMean = mean(weeklyPreSteps);
  const postMean = mean(weeklyPostSteps);
  const preSd = sd(weeklyPreSteps, preMean);
  const postSd = sd(weeklyPostSteps, postMean);
  const changePct = preMean > 0 ? Number((((postMean - preMean) / preMean) * 100).toFixed(1)) : 0;

  return {
    caseId,
    reviewStatus: 'DRAFT（待社工／護理師／物理治療師審閱）',
    stats: {
      n: weeklyPreSteps.length,
      preMean: Number(preMean.toFixed(1)),
      preSd: Number(preSd.toFixed(1)),
      postMean: Number(postMean.toFixed(1)),
      postSd: Number(postSd.toFixed(1)),
      changePct
    },
    plainForFamily: `${caseId} 透過「四肢壓力與踏階復健遊戲」練習後，每週踏階參與次數平均從 ${preMean.toFixed(1)} 次提升至 ${postMean.toFixed(1)} 次（進步 ${changePct > 0 ? '+' : ''}${changePct}%），今日雙腳左右施力平衡度達 ${sessionSummary.balanceScore.lowerLimbSymmetryPct}%、平均反應間隔 ${sessionSummary.avgReactionGapSec} 秒，顯示長輩參與復能遊戲動機良好、下肢協調穩定。`,
    plainForEvaluation: `【B17 自我照顧與運動成效佐證】${caseId} 導入 T11 踏階與 LimbFit 四肢感測遊戲前後測對照（n=${weeklyPreSteps.length}），踏階次數由 ${preMean.toFixed(1)} (SD=${preSd.toFixed(1)}) 提升至 ${postMean.toFixed(1)} (SD=${postSd.toFixed(1)})，變化率 +${changePct}%；上肢對稱度 ${sessionSummary.balanceScore.upperLimbSymmetryPct}%、下肢對稱度 ${sessionSummary.balanceScore.lowerLimbSymmetryPct}%。`,
    disclaimer: C_GROUP_DISCLAIMER
  };
}

export function buildCGroupDashboardHtml(sessionSummary, report) {
  return `<!DOCTYPE html>
<html lang="zh-Hant">
<head>
  <meta charset="UTF-8" />
  <title>C組 T11+T13 踏階與四肢復健成效儀表板</title>
  <style>
    body { font-family: "Microsoft JhengHei", sans-serif; padding: 24px; background: #f8fafc; color: #1e293b; }
    h1, h2 { color: #1f4e78; }
    .card { background: #fff; border: 1px solid #cbd5e1; border-radius: 10px; padding: 16px; margin-bottom: 16px; }
    .grid { display: grid; grid-template-columns: repeat(4, 1fr); gap: 12px; }
    .stat { background: #f1f5f9; padding: 12px; border-radius: 8px; text-align: center; }
    .stat strong { display: block; font-size: 22px; color: #1f4e78; }
    .warn { background: #fff7ed; border-left: 4px solid #ea580c; padding: 10px 12px; font-size: 13px; margin-bottom: 16px; }
  </style>
</head>
<body>
  <h1>Capstone C組：T11 踏階／LimbFit 遊戲 ＋ T13 統計白話成效報告</h1>
  <div class="warn">${C_GROUP_DISCLAIMER}</div>
  <div class="card">
    <h2>1. 今日復健遊戲即時彙整（${sessionSummary.caseId}）</h2>
    <div class="grid">
      <div class="stat"><span>總踏階次數</span><strong>${sessionSummary.totalSteps} 次</strong></div>
      <div class="stat"><span>平均反應間隔</span><strong>${sessionSummary.avgReactionGapSec} 秒</strong></div>
      <div class="stat"><span>上肢左右平衡度</span><strong>${sessionSummary.balanceScore.upperLimbSymmetryPct}%</strong></div>
      <div class="stat"><span>下肢左右平衡度</span><strong>${sessionSummary.balanceScore.lowerLimbSymmetryPct}%</strong></div>
    </div>
    <p style="margin-top:12px;font-size:14px;">四肢平均施力比例：左手 ${sessionSummary.limbAvgPercent.LH}%｜右手 ${sessionSummary.limbAvgPercent.RH}%｜左腳 ${sessionSummary.limbAvgPercent.LF}%｜右腳 ${sessionSummary.limbAvgPercent.RF}%</p>
  </div>
  <div class="card">
    <h2>2. T13 前後測統計與白話成效報告</h2>
    <p><strong>給家屬的白話說明：</strong>${report.plainForFamily}</p>
    <p><strong>給評鑑委員的佐證摘要：</strong>${report.plainForEvaluation}</p>
  </div>
</body>
</html>`;
}
