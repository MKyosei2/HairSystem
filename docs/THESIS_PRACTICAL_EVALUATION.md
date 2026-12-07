# Thesis Practical Evaluation

## 目的

局所編集に対して、単純な Frame Time だけではなく、

- 実際に編集された範囲
- Segment Group / Block の更新範囲
- 再利用できた範囲
- Full Dynamic fallback
- B0 と P の同一入力比較

を記録する。

## 実装経路

手動編集と正式実験は、可能な限り同じ EditStack / Sparse Edit 経路を使用する。

```text
Edit input
  -> EditStack
  -> ApplyEditStackToGuideFamiliesSparse
  -> changedPointIndices
  -> direct Segment Groups
  -> affected Blocks
  -> SG-APT
  -> Follower / Render dependency
```

`changedPointIndices` を直接編集範囲の根拠とし、単なる選択範囲を
「実際に変更された範囲」とは扱わない。

## B0 / P

- B0: 比較用の Full Dynamic baseline
- P: 安全に局所無効化できる場合だけ対象 Block を `Dirty_Edit` として処理
- 前提を満たせない場合: 既存の Full Dynamic path へ戻る

P が常に部分更新される、常に高速になる、とは仮定しない。

## Counter ABI

既存 Novelty01 の 64 Counter ABI は変更しない。

Thesis Practical Evaluation は別の Edit Episode CSV を出し、
既存 frame telemetry / Novelty01 telemetry と Report 側で結合する。

## Case 定義

`benchmarks/thesis_practical/*.json` を唯一の Case 定義とする。
Runner 内に T00-T07 の数値を重複して持たせない。

## 出力

### 追加した正式指標

- `Edit Commit-to-First-Present Latency`: Sparse editをGPU状態へCommitした時刻から、次に観測された S_OK の `Present()` が返るまでのQPC実測値。物理ディスプレイのinput-to-photon値とは呼ばない。
- `followerReconstructionGpuMilliseconds`: D3D11 timestamp queryでFollower再構築passを測定し、`sourceFrameIndex` が一致する `PerformanceSample` に遅延書き戻しする。
- `renderPreparationGpuMilliseconds`: 同様にRender Preparation passをtimestamp queryで測定し、元フレームへ遅延書き戻しする。

### Thesis Update State 可視化

Interactive debug時だけSegment Groupを次の優先順位で色分けする。

`Fallback (Red) > Edited (Magenta) > Updated (Yellow) > Reused (Cyan)`

Formal Performanceでは既存どおり `DebugColorMode::Natural` に固定し、このOverlayを測定workloadへ混入させない。

`HAIRGPU_THESIS_EDIT_EVAL=1` のとき、

`<run_name>_thesis_edits.csv`

を生成する。

既存の正式 Runner が生成する Frame / Novelty01 telemetry と
`HairSystem.exe --practical-report` で結合する。

## 実験時の原則

- Formal Performance: Release x64
- 可視化 Overlay / Debug Capture: Formal Performance では無効
- B0 / P は同一 Asset / Scenario / Seed
- 未取得値は 0 とみなさない
- Fallback は速度低下ではなく安全動作として別評価する

## 単一EXEの実測経路

完了した single-image-v1 の正式セッションを -FormalSession で指定し、
Run-ThesisPracticalEvaluation.ps1 の -Profile performance を実行する。
既定の T01-T07 / seeds 1,2 / repetitions 3 / B0,P は84件。
T00 は編集のない別の対照条件であり、この編集エピソード集計には含めない。
出力は正式セッション外に置き、90件に加算しない。
凍結入力、正式バイナリ、実行プロセスとWindow Guard、実測CSVを検証する。
同じ case/seed/repetition の B0/P で物理編集ハッシュ列が一致し、
編集と成功 Present の観測が揃った場合だけ実測取得を完了扱いとする。
GPU 実機での検証前は、結果取得の成功を保証しない。
