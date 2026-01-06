#!/usr/bin/env python3
# ==============================================
#  STA Auto Check (Python版, 批次CSV, stderr日誌)
#  - Replicates autoCheck.sh logic
#  - Uses time.perf_counter
#  - Logs to stderr, CSV data to stdout (for redirection)
#  - Fix: Use './sta' explicitly in subprocess
#  - Fix: Python 3.6 compatibility (universal_newlines)
#  - Robust: Ignores NFS stale locks
#  - 修正: 增加 stderr 上的詳細執行步驟日誌
#  - 修正: 處理 sta 執行失敗時的日誌格式
#  - 修正: 單人模式下，將 result.csv 寫入 checkResult
#  - 修正: Verifier 失敗時，在 stderr 印出詳細日誌
# ==============================================

import sys
import os
import subprocess
import shutil
import re
import csv
import argparse
import time
from pathlib import Path
from typing import List, Tuple, Dict, Any, Optional

# ======================== 可調參數 ========================
TEST_CASES = [
		# (case_name, lib_file_name)
		("c17", "test_lib.lib"),
		("c432", "test_lib.lib"),
		("case3", "lib3.lib"),
		("case4", "lib4.lib"),
		("case5", "lib5.lib"),
]
PATNUM = 4
PREC = int(os.environ.get("PREC", 6))
MAX_SEC = int(os.environ.get("MAX_SEC", 60)) # <-- 1min = 60s
# ==========================================================

# ---- 統一日誌 (全部走 stderr) ----
def log(*args, **kwargs):
		"""將訊息印到 stderr"""
		print(*args, file=sys.stderr, **kwargs)

# ---- 工具函式 ----
def fmt_ns_to_s(ns: int, p: int) -> str:
		"""將奈秒格式化為秒 (不含 ' s' 尾綴)"""
		if p < 0: p = 0
		if p > 9: p = 9
		s = ns // 1_000_000_000
		rem = ns % 1_000_000_000
		scale = 10**(9 - p)
		frac = rem // scale
		return f"{s}.{frac:0{p}d}"

def prepare_directories(base_dir: Path):
		"""準備 checkResult 資料夾"""
		check_dir = base_dir / "checkResult"
		try:
				if check_dir.exists():
						shutil.rmtree(check_dir)
				check_dir.mkdir(parents=True)
		except OSError as e:
				log(f"[WARN] 準備資料夾 {check_dir} 時出錯 (NFS?): {e}")
				if not check_dir.exists():
						check_dir.mkdir(parents=True, exist_ok=True)


def clean_txt_under_base(base_dir: Path):
		"""清除 base_dir 下的一級 .txt 檔案內容 (模擬 : > file)"""
		try:
				for f in base_dir.glob("*.txt"):
						if f.is_file():
								f.write_text("")
		except OSError as e:
				log(f"[WARN] 清除 txt 時出錯 {base_dir}: {e}")


def compile_one(base_dir: Path, binary_path: Path) -> bool:
		"""編譯單一學生專案"""
		log(f"[Compile] {base_dir}")
		log_path = base_dir / "make.log"
		try:
				with open(log_path, "w") as log_file:
						# make clean
						subprocess.run(
								["make", "clean"],
								cwd=base_dir,
								stdout=log_file,
								stderr=subprocess.STDOUT,
								universal_newlines=True
						)
						# make -j
						cp = subprocess.run(
								["make", "-j"],
								cwd=base_dir,
								stdout=log_file,
								stderr=subprocess.STDOUT,
								universal_newlines=True,
								check=True # 如果 make 失敗會拋出錯誤
						)
		except Exception as e:
				log(f"[ERROR] 編譯失敗（詳見 {log_path}）: {e}")
				return False

		if not (binary_path.exists() and os.access(binary_path, os.X_OK)):
				log(f"[ERROR] 找不到執行檔：{binary_path}")
				return False
		
		log("[OK] 編譯完成")
		return True

# ======================== 🟢 這裡是主要修改處 🟢 ========================
def run_tests(base_dir: Path, binary_path: Path, case_dir: str, lib_file: str) -> Tuple[int, str, List[str]]:
		"""
		執行單一 test case。
		回傳 (elapsed_ns, overall_status, step_statuses)
		"""
		v_file = Path(f"./testcase/{case_dir}/{case_dir}.v")
		pat_file = Path(f"./testcase/{case_dir}/{case_dir}.pat")
		lib_path = Path(f"./testcase/{lib_file}")
		
		step_statuses = ["x"] * PATNUM
		overall_status = "x"

		if not all(f.exists() for f in [v_file, pat_file, lib_path]):
				log(f"  [WARN] {case_dir} 缺少測試檔，跳過") # 增加 case_dir 資訊
				return -1, overall_status, step_statuses

		lib_name, module_name = "N/A", "N/A"
		try:
				lib_content = lib_path.read_text()
				lib_match = re.search(r"library\s*\(([^)]+)\)", lib_content)
				if lib_match: lib_name = lib_match.group(1)
				
				v_content = v_file.read_text()
				mod_match = re.search(r"module\s+([^( ]+)", v_content)
				if mod_match: module_name = mod_match.group(1)
		except Exception as e:
				log(f"  [ERROR] 解析檔案時出錯 {case_dir}: {e}")

		# --- Wall-Clock Time 計時 ---
		elapsed_ns = -1
		
		sta_command = [
				f"./{binary_path.name}", # 顯式使用 ./sta
				f"../{v_file.as_posix()}",
				"-l", f"../{lib_path.as_posix()}",
				"-i", f"../{pat_file.as_posix()}"
		]
		
		# --- 🟢 新增日誌 (執行 STA) ---
		log(f"  [Run] {case_dir:>6s} (./sta) ...", end="", flush=True)
		# --- ----------------------- ---
		
		t0 = time.perf_counter()
		
		# --- 🟢 修正：初始化 cp 與 timed_out ---
		cp: Optional[subprocess.CompletedProcess] = None
		timed_out = False
		
		try:
				cp = subprocess.run(
						sta_command,
						cwd=base_dir,
						stdout=subprocess.DEVNULL, # 隱藏 sta 的 stdout
						stderr=subprocess.PIPE,     # 捕捉 sta 的 stderr
						timeout=MAX_SEC,
						universal_newlines=True
				)
						
		except subprocess.TimeoutExpired:
				timed_out = True
				
		t1 = time.perf_counter()
		elapsed_ns = int((t1 - t0) * 1_000_000_000)
		# --- 計時結束 ---

		if timed_out:
				log(" [TIMEOUT]") # 接著 [Run]... 顯示
				return elapsed_ns, overall_status, step_statuses
		
		# --- 🟢 修正：日誌 (STA 執行時間/錯誤) ---
		if cp and cp.returncode != 0:
				# STA 執行了，但失敗了
				log(" [FAIL]") # 接著 [Run]... 顯示
				# 在新的一行印出詳細錯誤，並縮排
				log(f"    [WARN] {case_dir} sta 執行失敗, RC={cp.returncode}, stderr: {cp.stderr[:100]}...")
		elif cp: 
				# STA 執行了，且成功了 (cp.returncode == 0)
				log(f" [OK, {fmt_ns_to_s(elapsed_ns, 3)}s]")
		else:
				# 處理 cp = None 的罕見情況 (非 Timeout 錯誤)
				log(" [ERROR]")
				log(f"    [WARN] {case_dir} sta 未知執行錯誤")
		# --- ---------------------------------
		
		# prefix = f"*{module_name}"

		# def find_file(pattern: str):
		# 		matches = list(base_dir.glob(pattern))
		# 		if matches:
		# 				return matches[0]
		# 		return ""   # 找不到就給空字串，維持原本邏輯

		# dut_files = [
		# 		"",
		# 		find_file(f"{prefix}_load.txt"),
		# 		find_file(f"{prefix}_delay.txt"),
		# 		find_file(f"{prefix}_path.txt"),
		# 		find_file(f"{prefix}_gate_info.txt"),
		# ]


		prefix = f"{lib_name}_{module_name}"
		dut_files = [
				"",
				base_dir / f"{prefix}_load.txt",
				base_dir / f"{prefix}_delay.txt",
				base_dir / f"{prefix}_path.txt",
				base_dir / f"{prefix}_gate_info.txt",
		]
		g = f"testcase/golden/{case_dir}/golden_{case_dir}"
		golden_files = [
				"",
				Path(f"{g}_load.txt"),
				Path(f"{g}_delay.txt"),
				Path(f"{g}_path.txt"),
				Path(f"{g}_gate_info.txt"),
		]

		fail = False
		for s in range(1, PATNUM + 1):
				# --- 🟢 新增日誌 (執行 Verifier) ---
				log(f"    - Step {s} (verifier_{s}) ...", end="", flush=True)
				# --- ---------------------------
				
				log_file = base_dir / "checkResult" / f"check_step{s}.log"
				verifier_cmd = [
						f"./verifier_{s}",
						str(dut_files[s]),
						str(golden_files[s])
				]
				
				try:
						with open(log_file, "w") as f_out:
								subprocess.run(
										verifier_cmd,
										stdout=f_out,
										stderr=subprocess.STDOUT,
										universal_newlines=True
								)
						
						log_content = log_file.read_text().lower()
						if f"step{s} correct" in log_content:
								step_statuses[s-1] = "o"
						else:
								step_statuses[s-1] = "x"
								fail = True
				except Exception as e:
						log(f"[ERROR] Verifier {s} 執行失敗: {e}")
						fail = True

				# --- 🟢 修正：(Verifier 執行結果) ---
				log(f" [{step_statuses[s-1]}]")
				
				# --- 🟢 新增：(Verifier 失敗時印出日誌) ---
				if step_statuses[s-1] == "x":
						try:
								# 縮排印出 verifier log 內容
								log_content_raw = log_file.read_text().strip()
								for line in log_content_raw.splitlines():
										log(f"      | {line}")
						except Exception as e:
								log(f"      [WARN] 無法讀取 verifier 日誌: {e}")
				# --- ----------------------------------

		if not fail:
				overall_status = "o"

		return elapsed_ns, overall_status, step_statuses
# ======================== 🟢 修改結束 🟢 ========================


# ---- 單位學生：跑全部 case，回傳一行 CSV（不含換行）----
def run_one_student(student_dir: str) -> str:
		"""
		執行單一學生的所有流程。
		日誌會印到 stderr。
		回傳一個 CSV 字串 (不含換行)，用於 stdout。
		"""
		base_dir = Path(student_dir)
		binary_path = base_dir / "sta"
		
		# --- 🟢 修正：永遠先建立 checkResult 資料夾 ---
		# 這樣即使編譯失敗，單人模式也能寫入 csv
		if base_dir.is_dir():
				prepare_directories(base_dir)
		# --- ------------------------------------

		# 預設結果
		case_times_ns = [-1] * len(TEST_CASES)
		case_status = ["x"] * len(TEST_CASES)
		step_status: Dict[str, str] = {}
		for c in range(len(TEST_CASES)):
				for s in range(1, PATNUM + 1):
						step_status[f"{c}_{s}"] = "x"

		# 編譯與執行
		if base_dir.is_dir() and compile_one(base_dir, binary_path):
				# prepare_directories(base_dir) # <-- 舊位置
				clean_txt_under_base(base_dir)

				for i, (case_name, lib_file) in enumerate(TEST_CASES):
						# 清理舊日誌
						try:
								for log in (base_dir / "checkResult").glob("*.log"):
										log.unlink()
						except OSError as e:
								log(f"[WARN] 清除舊日誌失敗 (NFS?): {e}")

						elapsed_ns, overall_status, steps = run_tests(
								base_dir, binary_path, case_name, lib_file
						)
						
						case_times_ns[i] = elapsed_ns
						case_status[i] = overall_status
						for s_idx, s_status in enumerate(steps, 1):
								step_status[f"{i}_{s_idx}"] = s_status
		
		elif not base_dir.is_dir():
				log(f"[WARN] 找不到資料夾：{base_dir}")

		# 組出一行 CSV
		sid = base_dir.name
		if sid.endswith("_PA2"):
				sid = sid[:-4]
		
		row_parts = [sid]
		for c in range(len(TEST_CASES)):
				for s in range(1, PATNUM + 1):
						row_parts.append(step_status[f"{c}_{s}"])
				
				time_ns = case_times_ns[c]
				if time_ns >= 0:
						row_parts.append(fmt_ns_to_s(time_ns, PREC))
				else:
						row_parts.append("NA")
		
		return ",".join(row_parts)

def emit_header() -> str:
		"""回傳 CSV 表頭 (不含換行)"""
		header_parts = ["student_id"]
		for c_idx, (case_name, _) in enumerate(TEST_CASES):
				for s in range(1, PATNUM + 1):
						header_parts.append(f"{case_name}_step{s}_status")
				header_parts.append(f"{case_name}_runtime(s)")
		return ",".join(header_parts)

# ======================== 主流程 ========================
def main():
		parser = argparse.ArgumentParser(
				description="STA Auto Check (Python版, 批次CSV)",
				epilog="用法: \n"
							 "  批次: python3 auto_check.py roster.csv > results.csv\n"
							 "  單人: python3 auto_check.py *_PA2 (結果會存入 checkResult/result.csv)"
		)
		parser.add_argument(
				"input",
				help="roster.csv (名單) 或 *_PA2 (單一學生資料夾)"
		)
		
		if len(sys.argv) == 1:
				parser.print_help(sys.stderr)
				sys.exit(1)
				
		args = parser.parse_args()
		
		arg_path = Path(args.input)
		
		# 腳本的 stderr 用於輸出日誌
		
		if arg_path.is_dir():
				# --- 🟢 修正：單人模式 (寫入檔案) ---
				log(f">>> 處理 (單人模式)：{arg_path}")
				
				# 執行 (run_one_student 內部會確保 checkResult 存在)
				csv_row = run_one_student(str(arg_path))
				
				# 準備寫入
				header = emit_header()
				output_csv_path = arg_path / "checkResult" / "result.csv"
				
				try:
						with open(output_csv_path, "w", encoding="utf-8") as f:
								f.write(header + "\n")
								f.write(csv_row + "\n")
						log(f"[OK] 單人處理完畢。結果已寫入: {output_csv_path}")
				except Exception as e:
						log(f"[ERROR] 寫入單人 CSV 失敗: {e}")
				# --- ---------------------------

		elif arg_path.is_file():
				# CSV 名單模式 (輸出到 stdout)
				log(f"[INFO] 讀取名單：{arg_path}")
				
				# 1. 輸出表頭 (到 stdout)
				print(emit_header(), flush=True) 
				
				# 2. 逐一處理
				try:
						with open(arg_path, "r", encoding="utf-8-sig") as f:
								# 假設 CSV 格式簡單，直接讀取第一欄
								for line in f:
										first_col = line.split(",")[0].strip()
										
										# 清理 \r 和空白
										first_col = first_col.replace("\r", "").strip()
										
										if not first_col or first_col.lower() == "student_id":
												continue
												
										dir_name = f"{first_col}_PA2"
										log(f"\n>>> 處理 (批次模式)：{dir_name}")
										
										try:
												csv_row = run_one_student(dir_name)
												print(csv_row, flush=True) # 輸出 CSV (到 stdout)
										except FileNotFoundError as e:
												# 這是 ./sta 找不到的錯誤
												log(f"[ERROR] 執行 sta 失敗: {e}")
												log("[ERROR] 請檢查 'run_tests' 中的 'sta_command' 定義")
												print(f"{first_col}," + ",".join(["x"] * (len(TEST_CASES) * (PATNUM + 1))), flush=True)
										except Exception as e:
												log(f"[ERROR] 處理 {dir_name} 時發生未知錯誤: {e}")
												print(f"{first_col}," + ",".join(["x"] * (len(TEST_CASES) * (PATNUM + 1))), flush=True)
												
				except FileNotFoundError:
						# 這是 student.csv 找不到的錯誤
						log(f"[ERROR] 找不到檔案：{arg_path}")
						sys.exit(1)
				except Exception as e:
						log(f"[ERROR] 讀取 CSV 時出錯: {e}")
						sys.exit(1)
						
				log("\n[OK] 批次處理完畢。")
						
		else:
				log(f"[ERROR] 找不到檔案或資料夾：{arg_path}")
				sys.exit(1)

if __name__ == "__main__":
		main()