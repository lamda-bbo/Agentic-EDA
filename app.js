// =========================================================================
// Agentic EDA from Scratch — Dark Hardware Keynote + Apache ECharts
// All metrics verbatim from main.tex (Tables 3, 5, 6, 7, 8 & Figs 3-5)
// =========================================================================

const DESIGNS = [
  {
    id: "ariane136", label: "ariane136", macros: "136 SRAM macros",
    ng45: {
      pages: [37, 38, 39], commSetup: -0.108, oursSetup: 0.789,
      commPwr: 280.51, oursPwr: 272.94, commRwl: 4337.7, oursRwl: 4012.7,
      rows: [
        { m: "OpenROAD",   setup: "−2.085", hold: "−0.032", pwr: "318.18", area: "780,836", rwl: "7,456.9", viol: "0 / 323 / 6,305" },
        { m: "Commercial", setup: "−0.108", hold: "−0.042", pwr: "280.51", area: "748,011", rwl: "4,337.7", viol: "0 / 8 / 0" },
        { m: "Ours",       setup: "+0.789", hold: "+0.091", pwr: "272.94", area: "717,189", rwl: "4,012.7", viol: "0 / 0 / 0", ours: true }
      ]
    },
    asap7: {
      pages: [40, 41, 42], commSetup: 0.009, oursSetup: 1.241,
      commPwr: 155.73, oursPwr: 155.53, commRwl: 1079.9, oursRwl: 1016.2,
      rows: [
        { m: "OpenROAD",   setup: "−0.381", hold: "−0.061", pwr: "161.30", area: "39,296", rwl: "1,433.9", viol: "9,476 / 0 / 579" },
        { m: "Commercial", setup: "+0.009", hold: "0.000",  pwr: "155.73", area: "37,012", rwl: "1,079.9", viol: "0 / 0 / 0" },
        { m: "Ours",       setup: "+1.241", hold: "+0.034", pwr: "155.53", area: "36,557", rwl: "1,016.2", viol: "0 / 0 / 0", ours: true }
      ]
    }
  },
  {
    id: "ariane133", label: "ariane133", macros: "133 SRAM macros",
    ng45: {
      pages: [31, 32, 33], commSetup: 0.207, oursSetup: 0.781,
      commPwr: 214.72, oursPwr: 212.56, commRwl: 4289.5, oursRwl: 3922.7,
      rows: [
        { m: "OpenROAD",   setup: "−1.055", hold: "−0.819", pwr: "237.84", area: "756,225", rwl: "6,822.7", viol: "0 / 409 / 17,969" },
        { m: "Commercial", setup: "+0.207", hold: "−0.033", pwr: "214.72", area: "737,650", rwl: "4,289.5", viol: "0 / 2 / 0" },
        { m: "Ours",       setup: "+0.781", hold: "+0.021", pwr: "212.56", area: "710,033", rwl: "3,922.7", viol: "0 / 0 / 0", ours: true }
      ]
    },
    asap7: {
      pages: [34, 35, 36], commSetup: 0.076, oursSetup: 1.678,
      commPwr: 117.99, oursPwr: 117.83, commRwl: 1135.8, oursRwl: 995.2,
      rows: [
        { m: "OpenROAD",   setup: "−0.093", hold: "−0.226", pwr: "122.71", area: "41,429", rwl: "1,581.1", viol: "10,862 / 100 / 16,270" },
        { m: "Commercial", setup: "+0.076", hold: "0.000",  pwr: "117.99", area: "37,892", rwl: "1,135.8", viol: "0 / 0 / 1" },
        { m: "Ours",       setup: "+1.678", hold: "+0.037", pwr: "117.83", area: "37,490", rwl: "995.2",   viol: "0 / 0 / 0", ours: true }
      ]
    }
  },
  {
    id: "swerv", label: "swerv_wrapper", macros: "28 SRAM macros",
    ng45: {
      pages: [13, 14, 15], commSetup: 0.051, oursSetup: 0.228,
      commPwr: 267.31, oursPwr: 265.71, commRwl: 3119.2, oursRwl: 3068.7,
      rows: [
        { m: "OpenROAD",   setup: "−0.793", hold: "−0.140", pwr: "313.84", area: "662,199", rwl: "4,686.4", viol: "0 / 258 / 520" },
        { m: "Commercial", setup: "+0.051", hold: "+0.012", pwr: "267.31", area: "641,905", rwl: "3,119.2", viol: "0 / 4 / 0" },
        { m: "Ours",       setup: "+0.228", hold: "+0.051", pwr: "265.71", area: "641,835", rwl: "3,068.7", viol: "0 / 0 / 0", ours: true }
      ]
    },
    asap7: {
      pages: [16, 17, 18], commSetup: 0.007, oursSetup: 0.693,
      commPwr: 53.51, oursPwr: 53.19, commRwl: 982.8, oursRwl: 906.8,
      rows: [
        { m: "OpenROAD",   setup: "−0.022", hold: "−0.026", pwr: "59.23", area: "46,666", rwl: "1,258.0", viol: "6,828 / 0 / 534" },
        { m: "Commercial", setup: "+0.007", hold: "0.000",  pwr: "53.51", area: "44,891", rwl: "982.8",   viol: "0 / 0 / 0" },
        { m: "Ours",       setup: "+0.693", hold: "+0.034", pwr: "53.19", area: "44,888", rwl: "906.8",   viol: "0 / 0 / 0", ours: true }
      ]
    }
  },
  {
    id: "black_parrot", label: "black_parrot", macros: "24 SRAM macros",
    ng45: {
      pages: [19, 20, 21], commSetup: -0.016, oursSetup: 0.428,
      commPwr: 361.77, oursPwr: 358.92, commRwl: 3636.6, oursRwl: 3458.1,
      rows: [
        { m: "OpenROAD",   setup: "−12.499", hold: "+0.041", pwr: "427.57", area: "622,267", rwl: "5,750.0", viol: "0 / 148 / 1,256" },
        { m: "Commercial", setup: "−0.016",  hold: "+0.020", pwr: "361.77", area: "597,535", rwl: "3,636.6", viol: "0 / 26 / 0" },
        { m: "Ours",       setup: "+0.428",  hold: "+0.079", pwr: "358.92", area: "589,058", rwl: "3,458.1", viol: "0 / 0 / 0", ours: true }
      ]
    },
    asap7: {
      pages: [22, 23, 24], commSetup: 0.004, oursSetup: 0.447,
      commPwr: 62.48, oursPwr: 61.68, commRwl: 1044.8, oursRwl: 922.2,
      rows: [
        { m: "OpenROAD",   setup: "−0.170", hold: "−0.016", pwr: "71.46", area: "43,090", rwl: "1,257.7", viol: "8,460 / 0 / 104" },
        { m: "Commercial", setup: "+0.004", hold: "+0.004", pwr: "62.48", area: "41,546", rwl: "1,044.8", viol: "0 / 0 / 0" },
        { m: "Ours",       setup: "+0.447", hold: "+0.032", pwr: "61.68", area: "41,267", rwl: "922.2",   viol: "0 / 0 / 0", ours: true }
      ]
    }
  },
  {
    id: "bp_multi", label: "bp_multi", macros: "26 SRAM macros",
    ng45: {
      pages: [25, 26, 27], commSetup: -0.690, oursSetup: -0.254,
      commPwr: 743.15, oursPwr: 741.14, commRwl: 3025.3, oursRwl: 3020.0,
      rows: [
        { m: "OpenROAD",   setup: "−2.323", hold: "−0.533", pwr: "828.27", area: "550,704", rwl: "4,374.1", viol: "0 / 12 / 14" },
        { m: "Commercial", setup: "−0.690", hold: "+0.025", pwr: "743.15", area: "543,057", rwl: "3,025.3", viol: "0 / 0 / 0" },
        { m: "Ours",       setup: "−0.254", hold: "+0.058", pwr: "741.14", area: "535,729", rwl: "3,020.0", viol: "0 / 0 / 0", ours: true }
      ]
    },
    asap7: {
      pages: [28, 29, 30], commSetup: -0.172, oursSetup: -0.017,
      commPwr: 134.42, oursPwr: 134.05, commRwl: 884.0, oursRwl: 808.6,
      rows: [
        { m: "OpenROAD",   setup: "−0.910", hold: "−0.468", pwr: "150.85", area: "37,396", rwl: "1,104.4", viol: "4,424 / 0 / 164" },
        { m: "Commercial", setup: "−0.172", hold: "0.000",  pwr: "134.42", area: "35,713", rwl: "884.0",   viol: "0 / 0 / 2" },
        { m: "Ours",       setup: "−0.017", hold: "+0.017", pwr: "134.05", area: "35,634", rwl: "808.6",   viol: "0 / 0 / 0", ours: true }
      ]
    }
  },
  {
    id: "bp_fe", label: "bp_fe", macros: "11 SRAM macros",
    ng45: {
      pages: [1, 2, 3], commSetup: 0.015, oursSetup: 0.143,
      commPwr: 116.89, oursPwr: 113.99, commRwl: 1409.1, oursRwl: 1406.0,
      rows: [
        { m: "OpenROAD",   setup: "−1.138", hold: "−0.062", pwr: "129.37", area: "211,032", rwl: "1,738.1", viol: "0 / 144 / 768" },
        { m: "Commercial", setup: "+0.015", hold: "+0.079", pwr: "116.89", area: "206,345", rwl: "1,409.1", viol: "0 / 2 / 0" },
        { m: "Ours",       setup: "+0.143", hold: "+0.089", pwr: "113.99", area: "204,718", rwl: "1,406.0", viol: "0 / 0 / 0", ours: true }
      ]
    },
    asap7: {
      pages: [4, 5, 6], commSetup: 0.007, oursSetup: 0.816,
      commPwr: 25.51, oursPwr: 23.87, commRwl: 392.9, oursRwl: 359.5,
      rows: [
        { m: "OpenROAD",   setup: "+0.057", hold: "+0.035", pwr: "27.88", area: "16,237", rwl: "458.6", viol: "1,720 / 0 / 31" },
        { m: "Commercial", setup: "+0.007", hold: "+0.022", pwr: "25.51", area: "15,737", rwl: "392.9", viol: "0 / 0 / 0" },
        { m: "Ours",       setup: "+0.816", hold: "+0.042", pwr: "23.87", area: "15,471", rwl: "359.5", viol: "0 / 0 / 0", ours: true }
      ]
    }
  },
  {
    id: "bp_be", label: "bp_be", macros: "10 SRAM macros",
    ng45: {
      pages: [7, 8, 9], commSetup: 0.002, oursSetup: 0.054,
      commPwr: 116.49, oursPwr: 116.09, commRwl: 2305.6, oursRwl: 2254.6,
      rows: [
        { m: "OpenROAD",   setup: "−1.609", hold: "+0.037", pwr: "136.05", area: "250,914", rwl: "3,155.3", viol: "0 / 166 / 66" },
        { m: "Commercial", setup: "+0.002", hold: "+0.051", pwr: "116.49", area: "242,757", rwl: "2,305.6", viol: "0 / 3 / 0" },
        { m: "Ours",       setup: "+0.054", hold: "+0.064", pwr: "116.09", area: "238,751", rwl: "2,254.6", viol: "0 / 0 / 0", ours: true }
      ]
    },
    asap7: {
      pages: [10, 11, 12], commSetup: 0.003, oursSetup: 0.651,
      commPwr: 19.61, oursPwr: 19.42, commRwl: 588.2, oursRwl: 557.5,
      rows: [
        { m: "OpenROAD",   setup: "−0.202", hold: "−0.035", pwr: "22.32", area: "17,549", rwl: "716.7", viol: "2,909 / 0 / 73" },
        { m: "Commercial", setup: "+0.003", hold: "+0.022", pwr: "19.61", area: "16,768", rwl: "588.2", viol: "0 / 0 / 0" },
        { m: "Ours",       setup: "+0.651", hold: "+0.030", pwr: "19.42", area: "16,567", rwl: "557.5", viol: "0 / 0 / 0", ours: true }
      ]
    }
  }
];

const MILESTONES = [
  { sub: 3,  phase: "Phase 1 · Legal 0-DRC",      title: "#3 — First Legal 0-DRC, Double-CEC Layout", desc: "Builds ePlace-style placer, Abacus legalizer, and 187M-grid PathFinder 3D router from zero (0 DRC in 1.24 h)." },
  { sub: 4,  phase: "Phase 2 · Local STA & CTS",  title: "#4 — Surpasses OpenROAD (+3.71 ns vs. #3)", desc: "Adds local NLDM static timing analysis, fanout splitting, and placement-aware logic resynthesis inside one binary." },
  { sub: 7,  phase: "Phase 2 · Timing Closure",   title: "#7 — Setup Timing Closed (TNS = 0)", desc: "Adds paired-inverter low-power CTS, full-adder remapping, and critical-net detour optimization (+0.009 ns WNS)." },
  { sub: 10, phase: "Phase 2 · Dominance",        title: "#10 — Beats Commercial on All 7 Criteria", desc: "Adds via optimization and pin swapping to surpass the commercial baseline across all 5 PPA metrics (+0.116 ns)." },
  { sub: 17, phase: "Phase 3 · Coupling",         title: "#17 — Coupling-Aware Rerouting (+0.228 ns)", desc: "Calibrates internal timer via evaluator cutoff slack and layers coupling-capacitance modeling with incremental rerouting." },
  { sub: 31, phase: "Phase 3 · Useful Skew",      title: "#31 — Multi-Register Useful Skew (+0.306 ns)", desc: "Implements multi-register clock-skew scheduling with a 6-model delay filter, safely borrowing slack across flip-flops." },
  { sub: 51, phase: "Phase 4 · Refinement",       title: "#51 — Auto-Rollback & X8 Mux Buffering", desc: "Adds automatic rollback on timing/legality regressions alongside targeted X8 mux buffering (+0.342 ns)." },
  { sub: 68, phase: "Phase 4 · Peak Timing",      title: "#68 — Footprint-Preserving Sizing (+296 ps)", desc: "Applies in-place gate sizing that preserves cell footprint, reaching +0.347 ns setup WNS (+296 ps above commercial)." }
];

const LEADERBOARD = {
  skill: [
    { name: "GPT-6.3-Astra",   sub: "4 h adaptation",   logo: "GPT_6_3_Astra.png", color: "#A78BFA", score: 100.0, aDrc: "0",      aSet: "+0.174", aPwr: "271.7", sDrc: "0",      sSet: "+0.061", sPwr: "266.2", top: true },
    { name: "MiniMax-M4",      sub: "Claude Code",      logo: "MiniMax_M4.png",    color: "#34D399", score: 79.5,  aDrc: "0",      aSet: "+0.044", aPwr: "280.2", sDrc: "0",      sSet: "+0.011", sPwr: "278.2" },
    { name: "Commercial flow", sub: "Reference",        logo: "Commercial.png",    color: "#71717A", score: 72.7,  aDrc: "0",      aSet: "−0.108", aPwr: "280.5", sDrc: "0",      sSet: "+0.051", sPwr: "267.3" },
    { name: "MiMo-V2.6-Pro",   sub: "Claude Code",      logo: "MiMo_V2_6_Pro.png", color: "#8B5CF6", score: 56.8,  aDrc: "0",      aSet: "−0.095", aPwr: "292.8", sDrc: "337",    sSet: "−0.797", sPwr: "299.1" },
    { name: "DeepSeek-V4.1",   sub: "Flash-1214 · DSH", logo: "DeepSeek.png",      color: "#8B5CF6", score: 47.7,  aDrc: "0",      aSet: "+0.045", aPwr: "277.0", sDrc: "45,882", sSet: "−0.268", sPwr: "274.1" },
    { name: "Hy4",             sub: "Claude Code",      logo: "HY4.png",           color: "#8B5CF6", score: 38.6,  aDrc: "0",      aSet: "−0.230", aPwr: "291.6", sDrc: "1,348",  sSet: "−0.271", sPwr: "299.8" },
    { name: "Kimi-K3.1-Pro",   sub: "Claude Code",      logo: "Kimi_K3_1_Pro.png", color: "#8B5CF6", score: 34.1,  aDrc: "0",      aSet: "−0.036", aPwr: "292.6", sDrc: "37,670", sSet: "−0.598", sPwr: "322.9" }
  ],
  noskill: [
    { name: "GPT-6.3-Astra",   sub: "4 h adaptation",   logo: "GPT_6_3_Astra.png", color: "#A78BFA", score: 100.0, aDrc: "0",      aSet: "+0.174", aPwr: "271.7", sDrc: "0",      sSet: "+0.061", sPwr: "266.2", top: true },
    { name: "Commercial flow", sub: "Reference",        logo: "Commercial.png",    color: "#71717A", score: 72.7,  aDrc: "0",      aSet: "−0.108", aPwr: "280.5", sDrc: "0",      sSet: "+0.051", sPwr: "267.3" },
    { name: "Kimi-K3.1-Pro",   sub: "Claude Code",      logo: "Kimi_K3_1_Pro.png", color: "#6366F1", score: 43.2,  aDrc: "0",      aSet: "−0.198", aPwr: "297.1", sDrc: "1,079",  sSet: "−0.668", sPwr: "288.2" },
    { name: "DeepSeek-V4.1",   sub: "Flash-1214 · DSH", logo: "DeepSeek.png",      color: "#6366F1", score: 40.9,  aDrc: "0",      aSet: "+0.028", aPwr: "274.8", sDrc: "81,213", sSet: "−0.945", sPwr: "284.1" },
    { name: "MiMo-V2.6-Pro",   sub: "Claude Code",      logo: "MiMo_V2_6_Pro.png", color: "#6366F1", score: 36.4,  aDrc: "0",      aSet: "−0.152", aPwr: "290.5", sDrc: "7,471",  sSet: "−0.965", sPwr: "301.1" },
    { name: "MiniMax-M4",      sub: "Claude Code",      logo: "MiniMax_M4.png",    color: "#6366F1", score: 27.3,  aDrc: "577",    aSet: "−0.386", aPwr: "298.4", sDrc: "1,135",  sSet: "−0.386", sPwr: "316.1" },
    { name: "Hy4",             sub: "Claude Code",      logo: "HY4.png",           color: "#6366F1", score: 22.7,  aDrc: "20",     aSet: "−0.383", aPwr: "298.4", sDrc: "2,403",  sSet: "−1.113", sPwr: "288.2" }
  ]
};

const ISPD_ROWS = [
  { name: "Public total (8, weighted)",   base: "742.58",   win: "1,019.09", ours: "1,077.36", delta: "+58.27" },
  { name: "ariane_h1 (hidden)",           base: "67.97",    win: "75.08",    ours: "86.16",    delta: "+11.08", bNum: 67.97, wNum: 75.08, oNum: 86.16 },
  { name: "ariane_h2 (hidden)",           base: "54.30",    win: "73.45",    ours: "92.08",    delta: "+18.63", bNum: 54.30, wNum: 73.45, oNum: 92.08 },
  { name: "bsg_chip_h1 (hidden, 1.5M)",   base: "68.34",    win: "77.62",    ours: "85.19",    delta: "+7.57",  bNum: 68.34, wNum: 77.62, oNum: 85.19 },
  { name: "bsg_chip_h2 (hidden, 1.5M)",   base: "77.15",    win: "82.86",    ours: "93.28",    delta: "+10.42", bNum: 77.15, wNum: 82.86, oNum: 93.28 },
  { name: "Hidden total (4, weighted)",   base: "364.97",   win: "418.97",   ours: "481.58",   delta: "+62.61", bold: true },
  { name: "Overall total (12, weighted)", base: "1,107.55", win: "1,438.06", ours: "1,558.95", delta: "+120.89", total: true }
];

const THREED_ROWS = [
  { des: "aes_cipher_top (0.25 ns, 0)", m: "Commercial 2D",       s: "−0.207", h: "+0.032", p: "52.41",  a: "3,291",   w: "68.21" },
  { des: "",                            m: "Ours (Tool-Assisted)",s: "−0.174", h: "+0.030", p: "25.63",  a: "1,994",   w: "37.05", ours: true },
  { des: "",                            m: "Ours (From-Scratch)", s: "−0.127", h: "+0.036", p: "46.40",  a: "1,994",   w: "37.70", ours: true },
  { des: "riscv32i (0.95 ns, 4)",       m: "Commercial 2D",       s: "−0.176", h: "+0.021", p: "21.47",  a: "4,230",   w: "43.70" },
  { des: "",                            m: "Ours (Tool-Assisted)",s: "−0.040", h: "+0.035", p: "16.95",  a: "2,560",   w: "29.69", ours: true },
  { des: "",                            m: "Ours (From-Scratch)", s: "−0.210", h: "+0.036", p: "17.00",  a: "2,560",   w: "34.64", ours: true },
  { des: "jpeg_encoder (0.35 ns, 0)",   m: "Commercial 2D",       s: "−0.064", h: "+0.002", p: "121.14", a: "6,857",   w: "93.65" },
  { des: "",                            m: "Ours (Tool-Assisted)",s: "−0.062", h: "+0.003", p: "105.37", a: "4,145",   w: "93.33", ours: true },
  { des: "",                            m: "Ours (From-Scratch)", s: "−0.073", h: "+0.008", p: "122.50", a: "4,145",   w: "85.52", ours: true },
  { des: "swerv_wrapper (1.60 ns, 28)", m: "Commercial 2D",       s: "−0.567", h: "−0.112", p: "73.89",  a: "88,209",  w: "1,065.92" },
  { des: "",                            m: "Ours (Tool-Assisted)",s: "+0.008", h: "+0.004", p: "68.17",  a: "52,909",  w: "884.80", ours: true },
  { des: "ariane (0.90 ns, 37)",        m: "Commercial 2D",       s: "−1.175", h: "−0.024", p: "237.76", a: "119,218", w: "1,257.70" },
  { des: "",                            m: "Ours (Tool-Assisted)",s: "−1.296", h: "−0.004", p: "246.44", a: "71,647",  w: "787.90", ours: true }
];

// Shared ECharts styling tokens
const EC_TOOLTIP = {
  backgroundColor: "rgba(14, 16, 23, 0.96)",
  borderColor: "rgba(255,255,255,0.14)",
  borderWidth: 1,
  textStyle: { color: "#F5F5F7", fontFamily: "Inter, sans-serif", fontSize: 12 }
};
const EC_AXIS_LINE = { lineStyle: { color: "rgba(255,255,255,0.1)" } };
const EC_SPLIT_LINE = { lineStyle: { color: "rgba(255,255,255,0.06)" } };
const EC_LABEL = { color: "#A1A1AA", fontFamily: "JetBrains Mono, monospace", fontSize: 11 };

let activeDesign = "ariane136";
let activeNode = "ng45";
let activeMetric = "setup";
const charts = {};

function pad2(n) { return String(n).padStart(2, "0"); }

// =========================================================================
// 1. ECHARTS #1 — 14-Pair PPA Comparison
// =========================================================================
function renderChartPPA() {
  if (!charts.ppa) {
    charts.ppa = echarts.init(document.getElementById("chart-ppa"), null, { renderer: "svg" });
    charts.ppa.on("click", params => {
      const target = DESIGNS.find(d => d.label === params.name);
      if (target) {
        activeDesign = target.id;
        syncGallery();
      }
    });
  }
  const labels = DESIGNS.map(d => d.label);
  const nodeTxt = activeNode === "ng45" ? "Nangate45 · 45 nm" : "ASAP7 · 7 nm";
  const titleEl = document.getElementById("c1-title");

  if (activeMetric === "setup") {
    titleEl.textContent = `Setup WNS: Ours vs. Commercial Flow (${nodeTxt})`;
    const commData = DESIGNS.map(d => d[activeNode].commSetup);
    const oursData = DESIGNS.map(d => d[activeNode].oursSetup);
    charts.ppa.setOption({
      animationDuration: 450,
      tooltip: {
        ...EC_TOOLTIP,
        trigger: "axis",
        axisPointer: { type: "shadow" },
        valueFormatter: v => (v >= 0 ? "+" : "") + v.toFixed(3) + " ns"
      },
      legend: { top: 0, right: 0, textStyle: { color: "#A1A1AA", fontSize: 12 }, itemWidth: 12, itemHeight: 8 },
      grid: { left: 54, right: 20, top: 38, bottom: 30 },
      xAxis: { type: "category", data: labels, axisLine: EC_AXIS_LINE, axisTick: { show: false }, axisLabel: EC_LABEL },
      yAxis: {
        type: "value", name: "ns", nameTextStyle: { color: "#71717A", fontSize: 11 },
        axisLine: { show: false }, splitLine: EC_SPLIT_LINE, axisLabel: EC_LABEL
      },
      series: [
        {
          name: "Commercial Flow",
          type: "bar",
          barMaxWidth: 24,
          itemStyle: { color: "#3F3F46", borderRadius: [4, 4, 0, 0] },
          data: commData
        },
        {
          name: "Ours (From Scratch)",
          type: "bar",
          barMaxWidth: 24,
          itemStyle: {
            color: new echarts.graphic.LinearGradient(0, 0, 0, 1, [
              { offset: 0, color: "#C4B5FD" },
              { offset: 1, color: "#7C3AED" }
            ]),
            borderRadius: [4, 4, 0, 0]
          },
          label: {
            show: true, position: "top", color: "#E4E4E7", fontFamily: "JetBrains Mono", fontSize: 10.5,
            formatter: p => (p.value >= 0 ? "+" : "") + p.value.toFixed(2)
          },
          data: oursData
        }
      ]
    }, true);
  } else {
    const isPwr = activeMetric === "pwr";
    titleEl.textContent = isPwr
      ? `Total Power Reduction vs. Commercial Flow (${nodeTxt})`
      : `Routed Wirelength Reduction vs. Commercial Flow (${nodeTxt})`;
    const pcts = DESIGNS.map(d => {
      const c = d[activeNode];
      const base = isPwr ? c.commPwr : c.commRwl;
      const ours = isPwr ? c.oursPwr : c.oursRwl;
      return +(((base - ours) / base) * 100).toFixed(2);
    });
    charts.ppa.setOption({
      animationDuration: 450,
      tooltip: {
        ...EC_TOOLTIP,
        trigger: "axis",
        axisPointer: { type: "shadow" },
        valueFormatter: v => `−${v}% vs. Commercial`
      },
      grid: { left: 54, right: 20, top: 28, bottom: 30 },
      xAxis: { type: "category", data: labels, axisLine: EC_AXIS_LINE, axisTick: { show: false }, axisLabel: EC_LABEL },
      yAxis: {
        type: "value", name: "% cut", nameTextStyle: { color: "#71717A", fontSize: 11 },
        axisLine: { show: false }, splitLine: EC_SPLIT_LINE,
        axisLabel: { ...EC_LABEL, formatter: v => (v === 0 ? "0%" : `−${v}%`) }
      },
      series: [{
        name: isPwr ? "Power Cut" : "Wirelength Cut",
        type: "bar",
        barMaxWidth: 34,
        itemStyle: {
          color: new echarts.graphic.LinearGradient(0, 0, 0, 1, [
            { offset: 0, color: isPwr ? "#34D399" : "#A78BFA" },
            { offset: 1, color: isPwr ? "#059669" : "#6D28D9" }
          ]),
          borderRadius: [5, 5, 0, 0]
        },
        label: {
          show: true, position: "top", color: "#E4E4E7", fontFamily: "JetBrains Mono", fontSize: 11,
          formatter: p => `−${p.value}%`
        },
        data: pcts
      }]
    }, true);
  }
}

// =========================================================================
// 2. SILICON DIE GALLERY
// =========================================================================
function syncGallery() {
  document.querySelectorAll("#design-pills .chip-btn").forEach(b => b.classList.toggle("active", b.dataset.id === activeDesign));
  document.querySelectorAll("#node-toggle .seg-btn, #c1-node-toggle .seg-btn").forEach(b => b.classList.toggle("active", b.dataset.node === activeNode));

  const d = DESIGNS.find(x => x.id === activeDesign);
  const cfg = d[activeNode];
  document.getElementById("pl-title").textContent = d.label;
  document.getElementById("pl-macros").textContent = d.macros;
  document.getElementById("pl-node-badge").textContent = activeNode === "ng45" ? "Nangate45 · 45 nm" : "ASAP7 · 7 nm";

  document.getElementById("img-or").src = `assets/placements/p${pad2(cfg.pages[0])}.png`;
  document.getElementById("img-comm").src = `assets/placements/p${pad2(cfg.pages[1])}.png`;
  document.getElementById("img-ours").src = `assets/placements/p${pad2(cfg.pages[2])}.png`;

  document.getElementById("ppa-tbody").innerHTML = cfg.rows.map(r => `
    <tr class="${r.ours ? "row-win" : ""}">
      <td>${r.ours ? "Ours (From Scratch)" : r.m}</td>
      <td class="num ${r.ours ? "win-hi" : ""}">${r.setup}</td>
      <td class="num ${r.ours ? "win-hi" : ""}">${r.hold}</td>
      <td class="num">${r.pwr}</td>
      <td class="num">${r.area}</td>
      <td class="num">${r.rwl}</td>
      <td class="num ${r.ours ? "win-hi" : ""}">${r.viol}</td>
    </tr>
  `).join("");
}

function initPlacementControls() {
  const pills = document.getElementById("design-pills");
  DESIGNS.forEach(d => {
    const btn = document.createElement("button");
    btn.className = "chip-btn" + (d.id === activeDesign ? " active" : "");
    btn.textContent = d.label;
    btn.dataset.id = d.id;
    btn.onclick = () => { activeDesign = d.id; syncGallery(); };
    pills.appendChild(btn);
  });

  document.querySelectorAll("#node-toggle .seg-btn, #c1-node-toggle .seg-btn").forEach(btn => {
    btn.onclick = () => { activeNode = btn.dataset.node; syncGallery(); renderChartPPA(); };
  });
  document.querySelectorAll("#c1-metric-toggle .seg-btn").forEach(btn => {
    btn.onclick = () => {
      activeMetric = btn.dataset.metric;
      document.querySelectorAll("#c1-metric-toggle .seg-btn").forEach(b => b.classList.toggle("active", b === btn));
      renderChartPPA();
    };
  });

  syncGallery();
  renderChartPPA();
}

// =========================================================================
// 3. ECHARTS #2 — 70-Submission Evolution Curve
// =========================================================================
async function initEvolutionChart() {
  let evData;
  try {
    const res = await fetch("assets/evolution_data.json");
    evData = await res.json();
  } catch (e) { return; }

  const subs = evData.main_subs.filter(s => s.qualified && s.wns_ns !== null);
  let best = -999;
  const pts = subs.map(s => {
    if (s.wns_ns > best) best = s.wns_ns;
    return { sub: s.sub, hours: s.hours, best, raw: s.wns_ns, data: s };
  });
  // Clip visual bottom for readability (-1.0 ns) while keeping exact tooltip value
  const linePts = pts.filter(p => p.hours >= 1.4).map(p => [p.hours, p.best]);

  charts.evo = echarts.init(document.getElementById("chart-evo"), null, { renderer: "svg" });
  charts.evo.setOption({
    animationDuration: 500,
    tooltip: {
      ...EC_TOOLTIP,
      trigger: "axis",
      formatter: items => {
        const pt = items[0];
        if (!pt) return "";
        return `<strong>${pt.value[0].toFixed(1)} h</strong><br/>Best Setup WNS: <span style="color:#A78BFA">${pt.value[1] >= 0 ? "+" : ""}${pt.value[1].toFixed(3)} ns</span>`;
      }
    },
    grid: { left: 50, right: 18, top: 24, bottom: 26 },
    xAxis: {
      type: "value", min: 0, max: 24, interval: 4,
      axisLine: EC_AXIS_LINE, splitLine: { show: false },
      axisLabel: { ...EC_LABEL, formatter: v => `${v}h` }
    },
    yAxis: {
      type: "value", min: -0.9, max: 0.45,
      axisLine: { show: false }, splitLine: EC_SPLIT_LINE,
      axisLabel: { ...EC_LABEL, formatter: v => (v > 0 ? "+" : "") + v.toFixed(1) }
    },
    series: [{
      type: "line",
      step: "end",
      showSymbol: false,
      lineStyle: { color: "#A78BFA", width: 2.5 },
      areaStyle: {
        color: new echarts.graphic.LinearGradient(0, 0, 0, 1, [
          { offset: 0, color: "rgba(167, 139, 250, 0.28)" },
          { offset: 1, color: "rgba(167, 139, 250, 0.0)" }
        ])
      },
      data: linePts,
      markLine: {
        silent: true,
        symbol: "none",
        data: [
          {
            yAxis: 0.051,
            lineStyle: { color: "#34D399", type: "dashed", width: 1.4 },
            label: { formatter: "Commercial (+0.051 ns)", color: "#34D399", position: "insideEndTop", fontFamily: "JetBrains Mono", fontSize: 10.5 }
          },
          {
            yAxis: -0.793,
            lineStyle: { color: "#71717A", type: "dashed", width: 1.2 },
            label: { formatter: "OpenROAD (−0.793 ns)", color: "#71717A", position: "insideEndTop", fontFamily: "JetBrains Mono", fontSize: 10.5 }
          }
        ]
      }
    }]
  });

  const subMap = Object.fromEntries(pts.map(p => [p.sub, p.data]));
  const btnBar = document.getElementById("milestone-buttons");

  function selectMs(subId) {
    const m = MILESTONES.find(x => x.sub === subId);
    const s = subMap[subId];
    btnBar.querySelectorAll(".ms-btn").forEach(b => b.classList.toggle("active", +b.dataset.sub === subId));
    const wns = (s.wns_ns >= 0 ? "+" : "−") + Math.abs(s.wns_ns).toFixed(3) + " ns";
    const tns = s.tns_ns === 0 ? "0.0 ns" : "−" + Math.abs(s.tns_ns).toFixed(1) + " ns";
    document.getElementById("evo-detail").innerHTML = `
      <div class="ms-detail-top">
        <h4>${m.title}</h4>
        <span class="panel-kicker" style="margin:0;">${m.phase}</span>
      </div>
      <p>${m.desc}</p>
      <div class="ms-metrics">
        <span>Time <strong>${s.hours.toFixed(1)} h</strong></span>
        <span>WNS <strong style="color:#34D399">${wns}</strong></span>
        <span>TNS <strong>${tns}</strong></span>
        <span>Power <strong>${s.power_mw.toFixed(1)} mW</strong></span>
      </div>
    `;
  }

  MILESTONES.forEach(m => {
    const b = document.createElement("button");
    b.className = "ms-btn";
    b.dataset.sub = m.sub;
    b.textContent = `#${m.sub}`;
    b.onclick = () => selectMs(m.sub);
    btnBar.appendChild(b);
  });
  selectMs(10);
}

// =========================================================================
// 4. ECHARTS #3 & #4 — RSI Zero-Shot DRC Cliff & Warm-Start Runtime
// =========================================================================
function initRSICharts() {
  charts.rsiDrc = echarts.init(document.getElementById("chart-rsi-drc"), null, { renderer: "svg" });
  charts.rsiDrc.setOption({
    tooltip: { ...EC_TOOLTIP, trigger: "axis", axisPointer: { type: "shadow" } },
    grid: { left: 148, right: 92, top: 18, bottom: 26 },
    xAxis: { type: "log", min: 1, max: 100000, axisLine: EC_AXIS_LINE, splitLine: EC_SPLIT_LINE, axisLabel: EC_LABEL },
    yAxis: {
      type: "category", inverse: true,
      data: ["Early Snapshot", "Evolved v5 (0-shot)", "Warm-Start (71.9m)"],
      axisLine: EC_AXIS_LINE, axisTick: { show: false }, axisLabel: { ...EC_LABEL, color: "#E4E4E7" }
    },
    series: [{
      type: "bar",
      barMaxWidth: 24,
      data: [
        { value: 33346, itemStyle: { color: "#52525B", borderRadius: [0, 5, 5, 0] }, label: { show: true, position: "right", formatter: "33,346", color: "#A1A1AA", fontFamily: "JetBrains Mono", fontSize: 11 } },
        { value: 170,   itemStyle: { color: "#A78BFA", borderRadius: [0, 5, 5, 0] }, label: { show: true, position: "right", formatter: "170 (−99.5%)", color: "#C4B5FD", fontFamily: "JetBrains Mono", fontSize: 11 } },
        { value: 1,     itemStyle: { color: "#34D399", borderRadius: [0, 5, 5, 0] }, label: { show: true, position: "right", formatter: "0 DRC · R=1", color: "#34D399", fontFamily: "JetBrains Mono", fontSize: 11 } }
      ]
    }]
  });

  charts.rsiTime = echarts.init(document.getElementById("chart-rsi-time"), null, { renderer: "svg" });
  charts.rsiTime.setOption({
    tooltip: { ...EC_TOOLTIP, trigger: "axis", axisPointer: { type: "shadow" }, valueFormatter: v => `${v} min` },
    grid: { left: 136, right: 96, top: 18, bottom: 26 },
    xAxis: { type: "value", max: 200, axisLine: EC_AXIS_LINE, splitLine: EC_SPLIT_LINE, axisLabel: { ...EC_LABEL, formatter: v => `${v}m` } },
    yAxis: {
      type: "category", inverse: true,
      data: ["ariane136 · Comm.", "ariane136 · M5", "swerv · Comm.", "swerv · M5"],
      axisLine: EC_AXIS_LINE, axisTick: { show: false }, axisLabel: { ...EC_LABEL, color: "#E4E4E7" }
    },
    series: [{
      type: "bar",
      barMaxWidth: 20,
      data: [
        { value: 130.2, itemStyle: { color: "#3F3F46", borderRadius: [0, 4, 4, 0] }, label: { show: true, position: "right", formatter: "130.2 m", color: "#A1A1AA", fontFamily: "JetBrains Mono", fontSize: 11 } },
        { value: 71.9,  itemStyle: { color: "#34D399", borderRadius: [0, 4, 4, 0] }, label: { show: true, position: "right", formatter: "71.9 m (1.81×)", color: "#34D399", fontFamily: "JetBrains Mono", fontSize: 11 } },
        { value: 100.5, itemStyle: { color: "#3F3F46", borderRadius: [0, 4, 4, 0] }, label: { show: true, position: "right", formatter: "100.5 m", color: "#A1A1AA", fontFamily: "JetBrains Mono", fontSize: 11 } },
        { value: 154.4, itemStyle: { color: "#A78BFA", borderRadius: [0, 4, 4, 0] }, label: { show: true, position: "right", formatter: "154.4 m", color: "#C4B5FD", fontFamily: "JetBrains Mono", fontSize: 11 } }
      ]
    }]
  });
}

// =========================================================================
// 5. ECHARTS #5 — Open-Weight Transfer Lift + Leaderboard
// =========================================================================
function initTransferSection() {
  charts.transfer = echarts.init(document.getElementById("chart-transfer"), null, { renderer: "svg" });
  const models = ["MiniMax-M4", "MiMo-V2.6-Pro", "DeepSeek-V4.1", "Hy4", "Kimi-K3.1-Pro"];
  charts.transfer.setOption({
    tooltip: { ...EC_TOOLTIP, trigger: "axis", axisPointer: { type: "shadow" } },
    legend: { top: 0, right: 0, textStyle: { color: "#A1A1AA", fontSize: 12 }, itemWidth: 12, itemHeight: 8 },
    grid: { left: 122, right: 36, top: 44, bottom: 26 },
    xAxis: { type: "value", min: 0, max: 100, axisLine: EC_AXIS_LINE, splitLine: EC_SPLIT_LINE, axisLabel: EC_LABEL },
    yAxis: { type: "category", inverse: true, data: models, axisLine: EC_AXIS_LINE, axisTick: { show: false }, axisLabel: { ...EC_LABEL, color: "#E4E4E7" } },
    series: [
      {
        name: "Codebase Only",
        type: "bar",
        barMaxWidth: 14,
        itemStyle: { color: "#3F3F46", borderRadius: [0, 4, 4, 0] },
        data: [27.3, 36.4, 40.9, 22.7, 43.2]
      },
      {
        name: "Codebase + SKILL.md",
        type: "bar",
        barMaxWidth: 14,
        itemStyle: {
          color: p => (p.value > 72.7 ? "#34D399" : "#A78BFA"),
          borderRadius: [0, 4, 4, 0]
        },
        label: { show: true, position: "right", color: "#E4E4E7", fontFamily: "JetBrains Mono", fontSize: 11, formatter: "{c}" },
        data: [79.5, 56.8, 47.7, 38.6, 34.1],
        markLine: {
          silent: true,
          symbol: "none",
          data: [{
            xAxis: 72.7,
            lineStyle: { color: "#A1A1AA", type: "dashed", width: 1.4 },
            label: { formatter: "Commercial (72.7)", color: "#E4E4E7", position: "insideEndTop", distance: 6, fontFamily: "JetBrains Mono", fontSize: 11 }
          }]
        }
      }
    ]
  });

  const renderLb = group => {
    document.getElementById("lb-tbody").innerHTML = LEADERBOARD[group].map(r => `
      <tr class="${r.top ? "row-win" : ""}">
        <td>
          <div class="model-cell">
            <img class="model-logo" src="assets/logos/${r.logo}" alt="${r.name}" />
            <div>
              <div class="model-name">${r.name}</div>
              <div class="model-sub">${r.sub}</div>
            </div>
          </div>
        </td>
        <td>
          <div class="score-bar-cell">
            <div class="bar-track"><div class="bar-fill" style="width:${r.score}%;background:${r.color};"></div></div>
            <span class="score-num">${r.score === 100 ? "100" : r.score.toFixed(1)}</span>
          </div>
        </td>
        <td class="num ${r.aDrc === "0" ? "win-hi" : ""}">${r.aDrc}</td>
        <td class="num">${r.aSet}</td>
        <td class="num">${r.aPwr}</td>
        <td class="num ${r.sDrc === "0" ? "win-hi" : ""}">${r.sDrc}</td>
        <td class="num">${r.sSet}</td>
        <td class="num">${r.sPwr}</td>
      </tr>
    `).join("");
  };

  document.querySelectorAll("#lb-toggle .seg-btn").forEach(btn => {
    btn.onclick = () => {
      document.querySelectorAll("#lb-toggle .seg-btn").forEach(b => b.classList.toggle("active", b === btn));
      renderLb(btn.dataset.group);
    };
  });
  renderLb("skill");
}

// =========================================================================
// 6. ECHARTS #6 & #7 — ISPD 2026 & 3D-IC Tabs
// =========================================================================
function initBeyondSection() {
  const hidden = ISPD_ROWS.filter(r => r.bNum);
  charts.ispd = echarts.init(document.getElementById("chart-ispd"), null, { renderer: "svg" });
  charts.ispd.setOption({
    tooltip: { ...EC_TOOLTIP, trigger: "axis", axisPointer: { type: "shadow" } },
    legend: { top: 0, right: 0, textStyle: { color: "#A1A1AA", fontSize: 12 }, itemWidth: 12, itemHeight: 8 },
    grid: { left: 48, right: 20, top: 36, bottom: 28 },
    xAxis: { type: "category", data: hidden.map(r => r.name.replace(" (hidden", "\n(hidden")), axisLine: EC_AXIS_LINE, axisTick: { show: false }, axisLabel: EC_LABEL },
    yAxis: { type: "value", min: 40, max: 100, axisLine: { show: false }, splitLine: EC_SPLIT_LINE, axisLabel: EC_LABEL },
    series: [
      { name: "Baseline (RSZ)", type: "bar", barMaxWidth: 22, itemStyle: { color: "#3F3F46", borderRadius: [4, 4, 0, 0] }, data: hidden.map(r => r.bNum) },
      { name: "Human Winner",   type: "bar", barMaxWidth: 22, itemStyle: { color: "#71717A", borderRadius: [4, 4, 0, 0] }, data: hidden.map(r => r.wNum) },
      {
        name: "GPT-6.3-Astra", type: "bar", barMaxWidth: 22,
        itemStyle: { color: new echarts.graphic.LinearGradient(0, 0, 0, 1, [{ offset: 0, color: "#C4B5FD" }, { offset: 1, color: "#7C3AED" }]), borderRadius: [4, 4, 0, 0] },
        label: { show: true, position: "top", color: "#34D399", fontFamily: "JetBrains Mono", fontSize: 10.5, formatter: p => hidden[p.dataIndex].delta },
        data: hidden.map(r => r.oNum)
      }
    ]
  });

  document.getElementById("ispd-tbody").innerHTML = ISPD_ROWS.map(r => `
    <tr class="${r.total ? "row-total" : ""}">
      <td>${r.name}</td>
      <td class="num">${r.base}</td>
      <td class="num">${r.win}</td>
      <td class="num win-hi">${r.ours}</td>
      <td class="num"><span class="delta-tag">${r.delta}</span></td>
    </tr>
  `).join("");

  document.getElementById("threed-tbody").innerHTML = THREED_ROWS.map(r => `
    <tr class="${r.ours ? "row-win" : ""}">
      <td>${r.des}</td>
      <td>${r.m}</td>
      <td class="num">${r.s}</td>
      <td class="num">${r.h}</td>
      <td class="num">${r.p}</td>
      <td class="num">${r.a}</td>
      <td class="num">${r.w}</td>
    </tr>
  `).join("");

  let init3d = false;
  function ensure3DChart() {
    if (init3d) { charts.threed.resize(); return; }
    init3d = true;
    charts.threed = echarts.init(document.getElementById("chart-3d"), null, { renderer: "svg" });
    charts.threed.setOption({
      tooltip: { ...EC_TOOLTIP, trigger: "axis", axisPointer: { type: "shadow" }, valueFormatter: v => `−${v}%` },
      legend: { top: 0, right: 0, textStyle: { color: "#A1A1AA", fontSize: 12 }, itemWidth: 12, itemHeight: 8 },
      grid: { left: 48, right: 20, top: 36, bottom: 28 },
      xAxis: { type: "category", data: ["aes_cipher_top", "riscv32i", "jpeg_encoder", "swerv_wrapper", "ariane"], axisLine: EC_AXIS_LINE, axisTick: { show: false }, axisLabel: EC_LABEL },
      yAxis: { type: "value", max: 50, axisLine: { show: false }, splitLine: EC_SPLIT_LINE, axisLabel: { ...EC_LABEL, formatter: v => (v === 0 ? "0%" : `−${v}%`) } },
      series: [
        { name: "Per-Die Footprint Cut", type: "bar", barMaxWidth: 24, itemStyle: { color: "#A78BFA", borderRadius: [4, 4, 0, 0] }, label: { show: true, position: "top", color: "#C4B5FD", fontFamily: "JetBrains Mono", fontSize: 10.5, formatter: "−{c}%" }, data: [39.4, 39.5, 39.6, 40.0, 39.9] },
        { name: "Routed Wirelength Cut", type: "bar", barMaxWidth: 24, itemStyle: { color: "#34D399", borderRadius: [4, 4, 0, 0] }, label: { show: true, position: "top", color: "#34D399", fontFamily: "JetBrains Mono", fontSize: 10.5, formatter: "−{c}%" }, data: [45.7, 32.1, 8.7, 17.0, 37.4] }
      ]
    });
  }

  document.querySelectorAll("#beyond-toggle .seg-btn").forEach(btn => {
    btn.onclick = () => {
      const tab = btn.dataset.tab;
      document.querySelectorAll("#beyond-toggle .seg-btn").forEach(b => b.classList.toggle("active", b === btn));
      document.getElementById("tab-ispd").classList.toggle("active", tab === "ispd");
      document.getElementById("tab-threed").classList.toggle("active", tab === "threed");
      document.getElementById("beyond-meta").textContent = tab === "ispd"
        ? "8 H BUILD · SINGLE GENERALIZING OPTIMIZER"
        : "17-LAYER 7 NM HYBRID-BONDING STACK · 14 VERIFICATION GATES";
      if (tab === "threed") ensure3DChart();
      else charts.ispd.resize();
    };
  });
}

// =========================================================================
// 7. COPY BIBTEX & RESIZE
// =========================================================================
function initBibtex() {
  const bind = btn => {
    btn.onclick = async () => {
      const txt = document.getElementById("bibtex-code").textContent;
      const orig = btn.textContent;
      try {
        await navigator.clipboard.writeText(txt);
        btn.textContent = "Copied ✓";
        setTimeout(() => (btn.textContent = orig), 1800);
      } catch (_) {
        document.getElementById("citation").scrollIntoView({ behavior: "smooth" });
      }
    };
  };
  bind(document.getElementById("copy-bib-btn"));
  bind(document.getElementById("hero-copy-bib"));
}

window.addEventListener("resize", () => {
  Object.values(charts).forEach(c => c && c.resize());
});

function initLightbox() {
  const box = document.getElementById("die-lightbox");
  const img = document.getElementById("lb-img");
  const cap = document.getElementById("lb-caption");
  const close = () => { box.classList.remove("open"); box.setAttribute("aria-hidden", "true"); };

  document.querySelectorAll(".die-mat img, .spotlight-media img").forEach(el => {
    el.addEventListener("click", () => {
      img.src = el.src;
      cap.textContent = el.alt || "Layout";
      box.classList.add("open");
      box.setAttribute("aria-hidden", "false");
    });
  });
  document.getElementById("lb-close").onclick = close;
  box.addEventListener("click", e => { if (e.target === box) close(); });
  document.addEventListener("keydown", e => { if (e.key === "Escape") close(); });
}

document.addEventListener("DOMContentLoaded", () => {
  initPlacementControls();
  initEvolutionChart();
  initRSICharts();
  initTransferSection();
  initBeyondSection();
  initBibtex();
  initLightbox();
});
