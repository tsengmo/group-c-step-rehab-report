import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import {
  analyzeRehabSession,
  generateCGroupPlainReport,
  buildCGroupDashboardHtml
} from '../src/cGroupRehabPipeline.js';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const EXPORT_DIR = path.resolve(__dirname, '../data/exports');
fs.mkdirSync(EXPORT_DIR, { recursive: true });

// 模擬接收自 ESP32_LimbFit.ino (DL/limbfit/*) 與 T11踏階復健遊戲.ino (t11/step) 的數據
const sessionSummary = analyzeRehabSession({
  caseId: 'Case_A01',
  forceSamples: [
    { LH: 45, RH: 42, LF: 70, RF: 68 },
    { LH: 52, RH: 48, LF: 75, RF: 72 },
    { LH: 60, RH: 55, LF: 80, RF: 76 }
  ],
  stepEvents: [
    { steps: 10, gap: 1.4 },
    { steps: 25, gap: 1.2 },
    { steps: 42, gap: 1.1 }
  ],
  limbEvents: ['LH1', 'RH1', 'LF2', 'RF2', 'LF3']
});

const report = generateCGroupPlainReport({
  caseId: 'Case_A01',
  weeklyPreSteps: [24, 26, 22, 25, 23],
  weeklyPostSteps: [34, 36, 33, 38, 35],
  sessionSummary
});

const html = buildCGroupDashboardHtml(sessionSummary, report);
const jsonPath = path.join(EXPORT_DIR, '2026-12-09_C組T11+T13成效報告.json');
const htmlPath = path.join(EXPORT_DIR, 'c_group_rehab_dashboard.html');
fs.writeFileSync(jsonPath, JSON.stringify({ sessionSummary, report }, null, 2), 'utf8');
fs.writeFileSync(htmlPath, html, 'utf8');

console.log('=== C組 T11+T13 復健遊戲與成效報告 ===');
console.log(`總踏階：${sessionSummary.totalSteps} 次｜平均反應間隔：${sessionSummary.avgReactionGapSec} 秒`);
console.log(`上肢平衡度：${sessionSummary.balanceScore.upperLimbSymmetryPct}%｜下肢平衡度：${sessionSummary.balanceScore.lowerLimbSymmetryPct}%`);
console.log('\n給家屬的白話說明：', report.plainForFamily);
console.log('\n✅ 已匯出儀表板：', htmlPath);
