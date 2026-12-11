**卒業論文**

# 高密度髪シミュレーションにおける適応的なGPU更新管理の研究

Guide/Follower方式を対象とするSG-APTの設計・実装・評価

**Adaptive GPU Update Management for High-Density Hair Simulation**  
Design, Implementation, and Evaluation of SG-APT for the Guide/Follower Approach

提出日（論文記載）：2026年12月14日　　指導教員：斎藤直宏
  
大学・学部・学科：東京国際工科専門職大学・ 工科学部・デジタルエンタテイメント学科
  
氏名：松野恭成

---

> **GitHub閲覧用案内**：このREADMEは論文本編です。実装・数式・全シナリオ・限界と改良計画の詳細は[技術補足資料（Appendix A～I）](appendix/README.md)を参照してください。

## HairSystem — project overview / open-source release

HairSystem is a C++17 / Direct3D 11 research implementation for dense hair
simulation. It studies Guide/Follower separation, segment-group adaptive
updates (SG-APT), state reuse and GPU scheduling. The formal protocol uses
100,000 displayed strands, 4,000 guides, 24 followers per guide, 128 guide
particles and paired B0/P comparisons. The 60 FPS target is evaluated using
p95 frame time, not inferred from a successful build or signing operation.

| 項目 | 内容 |
|---|---|
| 開発環境 | Windows x64、Visual Studio 2022 (v143)、Windows SDK、C++17、Direct3D 11 |
| ソリューション | [HairSystem.sln](HairSystem.sln) |
| 正式評価 | 保存記録の評価版70.31／正式評価契約70.32、B0/P各45回 |
| ソフトウェアライセンス | [MIT](LICENSE)（[適用範囲](LICENSE-SCOPE.md)を参照） |
| 開発への貢献 | [CONTRIBUTING.md](CONTRIBUTING.md) |
| セキュリティー報告 | [SECURITY.md](SECURITY.md) |
| コード署名と正式配布 | [Approved artifacts](docs/experiments/APPROVED_ARTIFACTS.md) |

### Build / release status

Open HairSystem.sln in Visual Studio 2022 and select Release / x64.
For formal builds, the existing approved release workflow owns the exact
build flags, provenance, signatures and runtime inventory. The ordinary
build is not a formal measurement. See
[the build workflow](.github/workflows/windows-build-test.yml) and
[the formal release guide](docs/experiments/APPROVED_ARTIFACTS.md).

The SignPath Foundation integration is optional and pending actual
enrollment. The repository does not claim Foundation sponsorship, a
production signing certificate or Windows execution permission. Only
reviewed artifacts from the configured production signing policy may be
used as approved inputs. No automatic paid fallback, self-signed production
release, or Windows security-policy change is performed. Formal results
must pass the actual execution, qualification and final evidence gates.

The original software is licensed under MIT. The thesis, appendix, figures,
research measurements, spreadsheets and third-party material are not
automatically relicensed by that grant. See [license scope](LICENSE-SCOPE.md).
The public README omits the student identification number.

## ABSTRACT

Real-time processing of high-density hair incurs costs not only in physical simulation but also in reconstructing display data. This study designs and implements GPU-Resident Segment-Group Adaptive Payload Type (SG-APT), which uses fixed management units corresponding to guide-strand segments and integrates dynamic-state allocation, reuse of stored geometry, and tracking of update ranges for follower strands and rendering. At a fixed workload of 100,000 displayed strands, a comparison between the baseline fully dynamic method (B0) and the proposed method incorporating SG-APT (P) showed that the mean of the 95th-percentile frame times across 18 conditions increased from 7.3659 ms to 26.0901 ms. No static reuse was observed in P. Reanalysis of the original records revealed capacity overflow and requests for fully dynamic processing in every performance-evaluation record. Future performance improvements require identifying conditions under which local reuse can occur and separately evaluating management overhead.

## 論文要旨

高密度な髪のリアルタイム処理では、物理計算だけでなく表示用データの再構築も負荷となる。本研究では、Guideの線分に対応する管理単位を固定し、動的状態の割当て、保存形状の再利用、Followerおよび描画データの変更区間を一体的に管理するSG-APTを設計・実装した。表示本数を10万本に固定し、既存の全動的方式（B0）とSG-APTを組み込んだ提案方式（P）を比較した結果、18条件におけるp95の平均値は7.3659 msから26.0901 msへ増加し、Pでは静的再利用が観測されなかった。原記録の再分析では容量超過と全動的処理要求が性能評価の全記録行で確認された。今後の性能改善には、局所再利用の成立条件を明らかにし、管理負荷を分離して評価する必要がある。

> 最終版（V5.6）に基づくGitHub閲覧用のMarkdown版。本文と付録の内容を掲載し、公開用に学籍番号を省略する。数値は論文に記載された保存記録および再分析に基づき、この更新で実験を再実行したものではない。

## 目次

- [第1章　はじめに](#chapter-1)
- [第2章　関連研究](#chapter-2)
- [第3章　問題設定と研究仮説](#chapter-3)
- [第4章　提案手法](#chapter-4)
- [第5章　実装](#chapter-5)
- [第6章　評価方法](#chapter-6)
- [第7章　実験結果](#chapter-7)
- [第8章　考察](#chapter-8)
- [第9章　限界と今後の課題](#chapter-9)
- [第10章　結論](#chapter-10)
- [参考文献](#references)
- [付録A～I](appendix/README.md)

---

<a id="chapter-1"></a>
## 第1章　はじめに

<a id="chapter-1-1"></a>
### 1.1　研究背景と課題

本研究の長期的な目標は、髪を一本ずつ制御し、実際の髪に近い形状や運動をリアルタイムに表現することである。ゲーム、映像、仮想空間における三次元キャラクターの髪は、頭部の移動、風、外部物体との接触、利用者による形状編集に応じて変化する。髪を多数の粒子列として計算すると見た目の自由度は高い一方、計算点と描画点の増大に伴い、物理計算と表示用データ更新の両方が負荷となる。60 FPSの画面更新を想定する場合、1フレームの予算は16.6667 msであり、髪に使える時間はその一部に限られる。

代表となる髪を物理計算し、周囲の髪をその結果から生成するGuide/Follower方式は、表示本数に比べて物理計算対象を抑えられる。しかしGuideの毛先のような狭い範囲だけが動いても、Followerの再構築や描画用位置のコピーが全体に及ぶ場合がある。物理計算の一部を省略しただけでは、髪システム全体を高速化できないという点が本研究の出発点である。

```mermaid
flowchart LR
R[頭部・毛根] --> G[Guide：代表毛の物理計算]
G --> F[Follower：周囲の毛を生成]
G --> V[描画]
F --> V
```

図1-1　頭部上の髪とGuide/Followerの関係（GitHub用模式図）

<a id="chapter-1-2"></a>
### 1.2　目的と研究の範囲

本研究の目的は、高密度なGuide/Follower型髪システムにおいて、局所的に更新を要する領域と安全に再利用できる領域を区別し、Guideの物理計算、Followerの再構築、描画用データの反映を一連の処理として管理する仕組みを設計・実装し、その効果と限界を評価することである。中心となる提案はGPU常駐型セグメントグループ適応ペイロード表現（SG-APT）であり、既存物理ソルバに代わる新しい力学モデルの提案ではない。実際の評価では、動作経路・品質・処理時間・メモリを区別して検証する。

SG-APTは、線分対応の状態管理、静的再利用の条件判定、必要時のみ有効な動的情報、GuideからFollower・描画への変更範囲伝達、および全動的処理への復帰を組み合わせる。研究上の意義はこれらの機構を統合する設計と、その実行実態を確認できる評価基盤にある。実装したこと、局所処理が実行されたこと、品質を維持したこと、処理時間が短縮したことは同義ではなく、別々に判定する。

<a id="chapter-1-3"></a>
### 1.3　研究上の貢献と論文の構成

本論文は、研究背景、先行研究との位置づけ、問題設定と仮説、提案手法、実装、評価方法、結果、考察、限界、結論の順に論証する。数式の導出、実装コード上の構造、全シナリオの数値および再現性の細目は付録A～Iへ分離し、本文から関連付録を参照する。この構成によって、本文だけで研究の結論を確認でき、技術的な再検証には付録を使用できるようにする。

本研究の貢献は、（1）Guide線分対応の固定識別単位と必要時の動的付加データ、Block単位の再利用判定を統合した実行時管理方式を設計したこと、（2）Guideの変更範囲からFollower再構築・描画Cache更新へ至る実装経路と、その利用実態を測る手段を整えたこと、（3）正式比較で期待した局所再利用が使われず性能が悪化した事実を、実行カウンタと対応付けて検証可能な形で示したことである。（1）（2）は設計・実装上の成果であり、（3）は得られた評価上の知見である。いずれも高速化の達成や一般的な安全性の証明を意味しない。

<a id="chapter-2"></a>
## 第2章　関連研究

<a id="chapter-2-1"></a>
### 2.1　関連研究の全体像

高密度な髪のリアルタイム処理に関する既存研究は、主に（a）物理モデル：髪をどのような物理モデルで表現・計算するか、（b）大量表示：多数のストランドをどのように効率よく表示するか、（c）接触・変形：接触や変形の品質をどのように保つか、（d）適応計算：計算量を状況に応じてどのように適応させるか、という異なる課題を扱ってきた。

<a id="chapter-2-2"></a>
### 2.2　物理モデル・GPU髪処理と接触安全性

PBD\[1\]・XPBD\[2\]は拘束条件に基づく位置更新を扱い、Discrete Elastic Rods\[3\]・Stable Cosserat Rods\[4\]は細長い構造の変形モデルを扱う。Nalu Demo\[5\]・TressFX\[6\]・Unreal Engine\[7\]はGPUでの髪の計算と大量表示の実用的な参照例であり、ADMM\[8\]と拡張Mass-Spring\[9\]は髪の動的計算の高速化を目的とする。SG-APTはこれらのSolver自体を置換せず、同じ制約条件の計算を行う領域と、その結果を表示へ伝える範囲を管理する。なお企業の実装資料\[6\]\[7\]は査読論文とは区別して引用する。

IPC\[10\]とCodimensional IPC\[11\]は接触処理の安全性を考えるための参照点である。SG-APTの静的Cacheは、入力Versionや衝突余裕が変化した場合に使い続けてはならない。しかし、本研究で実装した判定はIPCと同等の連続衝突や交差回避を保証するものではない。再利用候補を除外した後の動的処理や、共有点の更新結果を含めた品質確認が必要である。この差を明記して、既存研究の保証と本研究の安全側復帰を混同しない。

<a id="chapter-2-3"></a>
### 2.3　適応的GPU計算と局所編集

AGIPC\[17\]は接触Solver内部の代数的粗視化、Heterogeneous Subspace Corrections\[18\]は変形体の部分空間の使い分け、Progressing Level-of-Detail Animation\[19\]は物理解像度の段階的変更を中心とする。いずれもGPU上で局所状態に応じた計算量制御を扱う点で重要だが、SG-APTは物理自由度やSolverの解法を基本的に変えず、Guideの各Groupが保持する動的情報とその有効期間、後続処理への更新伝達を管理する。またCurvature Space Editing of Highly-Coiled Hair\[20\]は局所編集の入力側に関わり、編集点から影響するGuide・Follower・描画更新範囲が異なることを考える際の参照点である。

ニューラルネットワークを用いた髪の研究 [12]～[16][21][22] は学習による形状生成・復元・運動予測を主に扱う。本研究は既存のSolverの実行範囲を管理する点でこれらと異なる（付録A.8）。

<a id="chapter-2-4"></a>
### 2.4　本研究の位置づけ

これらの研究が物理計算の方法、接触処理、計算表現や編集方法を扱うのに対し、本研究は同じ髪の中でいつ、どの領域に計算と動的状態を割り当てるかを対象とする。Guideの一部だけが変わっても、Follower全体の再構築と描画用データ更新が広い範囲で発生すれば、物理計算の削減が総フレーム時間の短縮につながりにくい。

GPUによる並列物理計算、Guide/Follower方式、Sleeping、Cacheの再利用、局所更新、LODや適応計算は既存技術である。SG-APTの設計上の特徴は、Guide内の線分の識別情報を固定したまま動的状態の所有を切り替え、Block単位の再利用判定と後続表示の変更範囲を同じ更新管理に結び付ける点にある。ストランド一本全体の計算休止だけでは線分単位の変化を区別できず、Solver内部の局所化だけではFollower・描画の更新範囲が決まらない。本研究ではこの二つの管理粒度の差を扱う。外部手法との速度比較は行わず、既存のHairSystem全動的方式との比較で統合方式の実行状況を調べる（付録A.4～A.7）。

**表2-1　先行研究から参照した技術と本研究の対象**

| **研究・技術**          | **主要な参照点**          | **本研究で扱う差分**           |
|-------------------------|---------------------------|--------------------------------|
| 物理・細線 \[1\]–\[4\]  | PBD・XPBD・Rodの拘束計算  | Solverを変えず、状態管理に着目 |
| 大量表示 \[5\]–\[7\]    | GPU髪処理とGuide/Follower | 後続表示までDirtyを伝播        |
| 高密度Solver \[8\]\[9\] | ADMM・Mass-Springの高速化 | 計算方式と実行範囲を区別       |
| 安全性 \[10\]\[11\]     | 接触の安定化・貫通回避    | 再利用の許可条件を限定         |
| GPU適応 \[17\]–\[19\]   | 粗視化・部分空間・LOD     | 自由度を保ちPayloadを管理      |
| 局所編集 \[20\]         | カール髪の形状編集        | 変更伝播の依存範囲を管理       |

<a id="chapter-3"></a>
## 第3章　問題設定と研究仮説

<a id="chapter-3-1"></a>
### 3.1　対象規模と問題の定義

本研究のHairSystemは、物理計算するGuide 4,000本と、各Guideを参照して生成するFollower 24本ずつからなる。よってFollowerは4,000×24＝96,000本、表示ストランド総数は4,000×(1＋24)＝100,000本である。各ストランドは128点で構成し、Guideの物理計算点は4,000×128＝512,000点、Followerの表示点は96,000×128＝12,288,000点となる。表示点は合計12,800,000点である。10万本は頭髪全体を想定した高密度の固定負荷であり、実測した頭髪本数ではない。Guideは4%、Followerは96%であり、これらの設定は最適値の探索によって決定したものではない（付録B.2、I.1）。

隣り合う2点を1線分と数えると、128点のGuideには127線分がある。本実装では線分対応の管理単位をSegment Groupとするため、4,000×(128－1)＝508,000 Groupとなる。さらに1 Guideの127 Groupを最大32個ずつに区切ると4 Block必要であり、4,000×4＝16,000 Blockである。これらは評価対象の構成から導かれる値であり、実際に動的計算されたGroup数とは区別する。

この構成では、少数のGuide線分が変化しても、それらを参照するFollowerの再構築と描画用位置への反映が必要になる。また、静止状態の判定や動的情報の所有管理にも費用がかかる。さらに、保存形状の不適切な再利用は、制約違反、衝突貫通、表示の不連続、編集結果の未反映につながり得る。対象の削減量だけでなく、計算時間、メモリの実確保量、参照解との誤差を区別して扱う。

![図3-1　評価対象の構成と管理単位（模式図）](assets/figure-3-1.png)

図3-1　評価対象の構成と管理単位（模式図）

特に、実際に座標を変更した点、再計算の候補として指定した点、GPUで発行したスレッド、描画用バッファへ実際に書き込んだ点は異なる。例えば一つのGuideの少数の線分が変化しても、その親Guideに結びついた24本のFollowerには独自の補助運動と接触があるため、全更新が不要だと即断できない。評価では、Guideの計算対象集合、Follower再構築対象、Render Cache書込み候補をそれぞれ独立の尺度として記録する。

<a id="chapter-3-2"></a>
### 3.2　要求条件と仮説

提案方式の要求条件は、変化領域の識別（R1）、再利用前の安全性判定（R2）、動的情報と所有関係の管理（R3）、GuideからFollower・描画への更新伝達（R4）、局所化が不適切な場合の全動的経路への復帰（R5）である。これらを満たす機構として、以下の研究仮説を設定する。

H1は動的Groupが全体より少ない場合、品質を維持しつつ実際の計算対象を減らせるという仮説である。H2は必要なGroupにだけDynamic Payloadを有効化することで、動的状態の論理的利用量、さらに条件が整えばメモリ負担を減らせるという仮説である。H3はGuideの変更範囲をFollower・描画へ伝えることで実更新量を縮小できるという仮説、H4は再利用可能なBlockで詳細判定を省略できるという仮説、H5は局所管理が不利な場合に全動的経路へ移って処理負担の増加を抑えられるという仮説である。

五つの仮説は「実装できたから成立する」という関係ではない。例えばH2では動的レコードの使用件数が減っても予約済みのGPU容量が減るとは限らず、H3ではDirty点数が減っても全点分のスレッド起動が残り得る。H4の検証には実際のBlock再利用、H5には切替前後の時間・品質の比較が必要である。要求条件、数式と仮説ごとの検証指標は付録Bにまとめる。

H1とH4の検証には、静的なGroupやBlockの実際の再利用が発生する観測機会が必要である。H2は論理的なPayload数と予約済みGPUバッファの総容量を分け、H3は候補区間・実書込み・GPUスレッド起動・Follower参照解の形状差を分けて測る。H5では単に全動的経路が選択されたという記録だけでなく、切替に伴う追加処理と結果の品質を確認する。表3-1にそれぞれの検証条件をまとめる。

**表3-1　研究仮説と実証に必要な観測値（関連要求を併記）**

| 仮説 | 関連要求 | 検証する機構 | 仮説の検証指標 |
|---|---|---|---|
| H1 | R1・R2 | 局所Groupの抽出 | 対象削減と品質の維持 |
| H2 | R3 | 動的Payloadの分離 | 実使用数と総メモリの区別 |
| H3 | R1・R4 | Follower・描画の局所化 | 参照形状・書込み量・GPU時間 |
| H4 | R1・R2 | Block Certificate | 再利用の成立・詳細判定回数の削減 |
| H5 | R2・R3・R5 | 全動的への切替 | 切替理由・費用・品質の確認 |

H1～H5は第4章の4.2～4.6節にそれぞれ対応する。要求条件と仮説は番号による一対一対応ではない。正式実験原記録の再監査と追加分析は[付録I](appendix/README.md#appendix-i)に示す。

各仮説には必要な観測機会がある。再利用が一度も起きなければH1やH4の潜在的な効果を棄却できず、観測条件では有効性を実証できなかったと判断する。同じく、H5は全動的へ戻ったという記録だけで成立せず、切替前後の処理時間や追加管理費用の比較を要する。この区別を評価解釈の基本方針とする。

<a id="chapter-4"></a>
## 第4章　提案手法

<a id="chapter-4-1"></a>
### 4.1　SG-APTの基本方針と全体構成

SG-APTは既存の物理演算部（Solver）を置き換えるのではなく、髪のどの領域を計算し、どの情報を保持し、どの範囲を表示へ反映するかを適応的に管理する方式である。毛先だけが動く場合、毛根付近の形状を安全に再利用できれば毛先周辺だけを計算することが考えられる。ただし、力や接触、隣接線分からの影響があるため、単に動いていないという理由だけで再利用を許可しない。

H1はGroupの状態、H2は動的情報の所有、H3は表示更新、H4は階層的な判定、H5は経路選択を扱う。静的条件を満たしても安全性や整合性を確認できなければ再利用しない。動的情報の容量や管理に伴う負荷によっては全動的経路を選ぶ。

**表4-1　研究仮説に対応する判定条件と処理**

| 仮説・節 | 主な判定情報 | 判定結果・処理 |
|---|---|---|
| H1 / 4.2 | 位置変化、速度、継続履歴、入力・接触・境界 | 保存形状、変換、動的計算、修復等 |
| H2 / 4.3 | 状態、所有者・世代、容量 | Payload割当て・維持・解放等 |
| H3 / 4.4 | Group状態、Dirty、親Guideとの依存関係 | Guide・Follower・描画更新範囲 |
| H4 / 4.5 | Version、Dirty、安全余裕、有効期限 | 詳細判定省略または再検査 |
| H5 / 4.6 | 動的率、容量、要求、修復・誤判定、時間推定 | 局所処理または全動的経路 |

```mermaid
flowchart TD
 A[入力更新・安全条件] --> B{H5 経路選択}
 B -->|部分| C[H4 Block判定]
 C --> D[H1 Group判定]
 D --> E[H2 Payload管理・計算]
 B -->|全動的| F[全域の計算]
 E --> G[H3 Follower・描画更新]
 F --> G
 G --> H[次フレーム]
```

図4-1　SG-APTの機構間の関係と処理の概念フロー（GitHub用模式図）

<a id="chapter-4-2"></a>
### 4.2　Group単位の状態判定と局所計算（H1）

目的は形状品質を維持しながら実際に動的計算を必要とするGroupを抽出することである。位置変化、速度、静止条件の継続履歴、Root、外力、Collider、編集、Topology、依存関係の変更を確認する。Versionによって保存時と現在の情報の整合を確認し、Dirty情報で関連Group・Blockを再検査する。

**表4-2　Groupの状態と処理の意味**

| 状態 | 意味・処理 |
|---|---|
| StaticReuse | 安全条件を満たす保存形状を再利用 |
| StaticTransform | 毛根の変換を保存形状に反映 |
| Dynamic | 動的な物理計算を行う |
| Deferred | 処理の実行を一時的に保留 |
| Repair | 局所修復を試みる |
| ForcedDynamic | 動的処理を強制する |
| Invalid | 有効性を確認できず、安全側で処理 |

静的候補の閾値は位置変化0.1 mm、速度0.1 mm/frame、動的復帰時はそれぞれ0.2 mm、0.2 mm/frameである。静的条件の8フレーム連続成立、最小滞在時間、遷移予算によって頻繁な切替を抑えるが、安全上必要な無効化は妨げない。設定値であり、形状誤差の合格基準や最適値ではない（付録C.4、D.4.4、I.5）。

静的候補と安全な再利用を区別する。不適切な再利用は拘束違反、衝突対象への貫通、隣接線分との不連続を生じ得る。共有粒子は複数Groupの候補から一つの結果を決定し、条件を検証できない場合は動的計算・修復・全動的経路へ切り替える。

<a id="chapter-4-3"></a>
### 4.3　動的状態情報の分離と適応的な割当て（H2）

Segment GroupはGuide番号、線分位置、隣接関係、状態などを保持する固定コア（Fixed Core）と、前フレーム位置、速度、拘束・接触の補助情報であるDynamic Payloadを分離する。静的Groupでも固定コアと再利用する形状は保持し、動的Payloadは必要なGroupに割り当てる。Ownerは使用するGroup、Versionは情報の整合性、Generationは再割当て時の古い参照と新しい参照を区別するために用いる。容量不足の場合は4.6節の条件に従う。

| 静的Group | 動的Group |
|---|---|
| Fixed Core＋保存形状 | Fixed Core＋Dynamic Payload |
| 動的Payloadを論理的に所有しない場合がある | 前位置・速度・拘束・接触補助情報を割当て |

図4-2　固定コアと動的付加データの関係（GitHub用模式表）

管理対象のGroup数をN、固定コアの大きさをC、動的情報の大きさをD、有効な動的Group数をN_dとすると、

$$M_{active}=NC+N_dD$$

全Groupが動的情報を持つ場合の状態量との差は (N−N_d)D であり、追加管理領域Kを考慮した単純化モデルでは削減条件は (N−N_d)D > K となる。予約済みPayload Pool、Static Cache、Owner配列、作業一覧、Follower・描画バッファが必要となるため、論理上の有効量と実確保量を別々に評価する（付録B.3.2、C、I.5）。

<a id="chapter-4-4"></a>
### 4.4　GuideからFollower・描画への更新伝播（H3）

Guide Dirty RangeはDynamic、Repair、ForcedDynamic、Invalid、StaticTransformおよびDirtyフラグが残るGroupを候補とする。実際に座標が変化した点とは区別する。親GuideのDirty区間を対応するFollowerへ伝え、境界への影響を考慮して拡張する。Follower固有の元形状、追従係数、束化、時間依存運動、慣性、衝突補正による変化があるため、全点再構築との比較で区間外の更新漏れを検証する必要がある（付録C.8～C.9、D.5～D.6）。

Persistent Render Cacheへの部分描画経路ではGuideの全512,000点を毎フレームコピーし、Followerについては全12,288,000点に対応するGPUスレッドを起動した上でDirty範囲内だけを書き込む。主に削減できるのは書込み量であり、判定用スレッド起動数ではない。

128点のGuideの点60～64を編集すると、影響線分は59～64である。前後1線分を拡張するとFollower候補線分は58～65、候補点は58～66の9点で、24本のFollowerでは216点となる。全点更新の3,072点の約7.0%であるが、これは候補点数であって実書込み量やGPU時間の削減率ではない。

| 編集対象 | 範囲 |
|---|---|
| Guide編集点 | 60～64 |
| 影響線分 | 59～64 |
| Follower候補線分 | 58～65 |
| Follower候補点 | 58～66（9点） |
| 24本の候補点 | 216 / 3,072点 |

図4-3　局所編集時のGuideとFollowerの更新候補範囲（GitHub用模式表）

<a id="chapter-4-5"></a>
### 4.5　Block単位の階層的な再利用判定（H4）

最大32 GroupをBlockにまとめる。設定は16・32・64を選択でき、正式評価では32に固定した（付録C、I.1）。Block DescriptorにはVersion、Dirty理由、衝突判定上の余裕、有効期限を保持する。Block Certificateは現在の入力と情報が整合するときにGroupの詳細判定を省略できる条件付きの再利用判定である。条件を満たさない場合はGroup判定へ進む。32は正式測定条件であり、判定粒度の最適性は未検証である。

<a id="chapter-4-6"></a>
### 4.6　全動的処理への切替と安全性の確保（H5）

局所管理には分類、再利用判定、一覧化、Payload管理、後続処理の更新範囲生成などの追加費用が必要である。全体が動く場合や安全条件を確認できない場合は全動的処理へ復帰する。

**表4-3　測定時の全動的経路選択に関わる条件**

| 区分 | 条件・設定 | 意味 |
|---|---|---|
| 初期化 | 初期8フレーム | 全動的処理で初期状態を形成 |
| 効率 | 取得済み動的Group割合0.65以上 | 局所化の余地が小さい |
| 容量 | Payload容量超過 | 必要な動的情報を収容できない |
| 要求・安全 | 全動的要求、修復失敗、誤静的判定 | 局所処理継続が不適切 |
| 効率 | 処理時間の推定比較 | 両経路の費用を考慮 |

すべてを同時に満たす必要はない。動的率は取得済み計測値であり、現在フレームの値とは限らない。0.65は設定値であり最適値ではない（付録C.11、E.2.3、I.5）。全動的経路に戻っても状態管理・経路選択費用が残り得るためB0と同一性能になるとは限らない。H5の独立した効果は安全に比較できる対照条件で検証する。

<a id="chapter-5"></a>
## 第5章　実装

<a id="chapter-5-1"></a>
### 5.1　HairSystemへの統合

実装対象はDirect3D 11 Viewerであり、C++がGPUバッファ、処理経路と計測を管理し、HLSLのCompute Shaderが物理計算やFollower・描画データの更新を実行する。比較の基準であるB0は、SG-APTによる局所再利用を行わず、通常の全動的処理でGuideを更新する方式である。PはSG-APTを追加し、再利用可能な部分を判断して局所更新を試みる提案方式である。両方式の処理時間・メモリ・品質を比較する。

部分経路では、Blockの構築・無効化、Group状態の分類、必要な対象の列挙、Guide計算、Guide Dirty Rangeの集約、Follower更新区間の生成と再構築、Render Cache反映を行う。GPU上の一覧生成や間接実行の分岐も存在するが、実行可能なコードと正式測定中に使用された経路は区別する。加えて、物理計算前後に変更区間を伝える箇所があるため、カウンタを一意な実書込み件数と直ちに解釈しない。

Pでは、はじめに管理情報の初期化と変更・安全条件を確認し、部分更新が成立する場合にはGroup分類、Guideの必要部分の計算、Follower更新範囲の生成と再構築、描画用Cache反映を行う。局所更新が安全でない場合や全体が動的である場合は、通常の全動的処理へ戻る。したがって全動的へ戻ったPは計算対象の点ではB0に近いが、経路選択・状態管理などP固有の処理費用が残り得る。正式評価で両者が時間的に等価になるとは限らない。詳細な関数対応は付録Dに示す。

![図5-1　B0とPの処理の違い（模式図）](assets/figure-5-1.png)

図5-1　B0とPの処理の違い（模式図）

<a id="chapter-5-2"></a>
### 5.2　Followerと描画の実装上の注意点

通常のFollower全点生成とPの部分更新用Follower生成では、参照するデータ、係数、更新条件が一致しない部分がある。後者は親Guideの変形とFollower固有の元形状を合成し、時間依存の揺らぎ、慣性、衝突補正を適用する。Dirty区間外では位置を維持するため、全点再構築と同じ形状が得られるかは独立に検証する必要がある。処理関数名および計算順序の詳細は付録Dに記す。

実装にはSG-APTの周辺設計としてMicrotype、Mode Allocation、Physics Islands、Rod Repair、GPU-Resident Runtimeも存在する。これらはそれぞれ、局所データ表現、処理モードの割当て、局所物理領域の構成、修復処理、GPUタスク実行を支援する機構であり、SG-APTという中核のデータ型・状態管理と同一ではない。実装ファイルの存在、Shaderのロード、正式計測中のDispatch、参照解との品質一致、性能効果は段階的に別々の証拠を要する。各機構の定義・接続と実行証拠は付録D、正式測定での使用状況は付録Fに分けて記載する。

正式なP条件では、Microtype専用復号カウンタは0、Physics IslandsとRod Repairは無効、GPU-Residentの専用タスクカウンタも0であった。したがって、これらの機構の独立した性能効果を方式Pの総フレーム時間差から推定することはできない。一方、SG-APT本体のGroup状態管理、全動的への経路選択、Follower・描画への更新伝播に関係するコードは確認されている。実際のフレームでどこまで使用されたかは第7章のTelemetryに照らして判定する。

**表5-1　SG-APTを補助する機構と実行状況**

| 機構 | 役割・期待する効果 | 正式Performanceの記録 |
|---|---|---|
| Microtype | 局所状態量の小容量化 | 局所形式50%、専用復号0 |
| Mode Allocation | 状態に応じた処理方法の選択 | ほぼ全動的、専用カウンタ0 |
| Physics Islands | 関連する計算対象をまとめる | 無効 |
| Rod Repair | 局所的な形状・拘束誤差の修復 | 無効 |
| GPU-Resident Runtime | GPU上のタスク管理と起動 | 専用Task・間接実行カウンタ0 |

Microtypeの50%は方向保存形式7.751465 MBを全位置保存形式15.502930 MBと比較した値であり、システム全体のメモリ削減率ではない（付録F.4）。

**表5-2　処理段階と評価時の着眼点**

| **段階**     | **実装上の役割**                | **性能・品質上の留意点** |
|--------------|---------------------------------|--------------------------|
| Guide／Block | 分類・再利用判定・Solver        | 全件検査と共有点の整合   |
| Follower     | 親Guideと独自の運動から位置生成 | 全更新参照解との形状差   |
| 描画Cache    | 変更点を表示用位置へ反映        | 全スレッド判定費用が残る |
| 経路選択     | 部分更新と全動的の切替          | Fallbackと再初期化の費用 |

また、P側の描画キャッシュは、部分経路でGuideの全512,000点をコピーし、Followerは12,288,000点に対応するスレッドでDirty区間を判定する。Follower更新自体には間接実行を選択し得る経路があっても、描画用キャッシュのスレッド数がDirty点数に比例して小さくなるわけではない。この制約は「局所更新ができる」という設計の評価と、「End-to-Endで速い」という性能の評価を区別する重要な理由となる。

<a id="chapter-6"></a>
## 第6章　評価方法

<a id="chapter-6-1"></a>
### 6.1　比較条件と評価規模

正式比較では、全動的方式B0と提案方式Pを同一バイナリ・髪アセット・シナリオ入力で比較する契約を用いた。ここでシナリオとは、頭部の移動、風、Colliderとの接触、局所編集、カメラ距離、静的・動的状態の指定など、髪の計算や表示に影響する入力を組み合わせた評価ケースをいう。18種類（S01～S18）を設定し、入力条件が異なる場面で性能と安定性を比較した。物理刻み1/60秒、Solver反復6回、解像度1920×1080、VSync無効、Release x64を用い、保存記録の計算機はWindows 11 Home、Intel Core i7-14700、GeForce RTX 4070 Ti SUPERであった。

正式セッションはPilot 10、Quality 36、Performance 36、Determinism 4、Soak 4の計90実行であり、B0とPが各45実行を占める。Performanceでは18シナリオの中央値・平均・p95、60 FPS予算内割合、各シナリオのピークメモリを比較する。長時間測定ではSoakを用いる。これらの統計値はシナリオごとに求めた統計量を平均しているため、全フレームをまとめた中央値やp95とは同一ではない。

保存記録の評価版は70.31、付録Eの正式評価契約は70.32であり、版の対応は原記録の版情報で確認する（付録E.11、I.1）。B0とPの保存設定では合否閾値が異なるため、Pの評価基準をB0にも適用して再判定した（付録I.2）。

**表6-1　正式性能評価の判定基準**

| 評価項目 | 達成基準 |
|---|---|
| 平均FPS | 60以上 |
| 60 FPS予算内割合 | 95%以上 |
| 予算超過率 | 5%以下 |
| p95 | 16.6667 ms以下 |
| p99 | 20 ms以下 |
| 単一フレーム時間 | 50 ms以下 |
| 100 ms超フレーム | 0件 |

**表6-2　正式セッションの内訳**

| 区分 | B0 | P | 計 | 準備／計測（1回・フレーム） |
|---|---:|---:|---:|---|
| Pilot | 5 | 5 | 10 | 300／1,800 |
| Quality | 18 | 18 | 36 | 600／6,000 |
| Performance | 18 | 18 | 36 | 600／6,000 |
| Determinism | 2 | 2 | 4 | 600／6,000 |
| Soak | 2 | 2 | 4 | 600／108,000 |
| 合計 | 45 | 45 | 90 | — |

正式比較は原則として1種類の乱数シードを使用し、90実行は独立した90回の反復比較を表すものではない。

記録された正式セッションの計測フレーム数は、Pilotが18,000、Qualityが216,000、Performanceが216,000、Determinismが24,000、Soakが432,000で、合計906,000フレームである。Performanceでは18シナリオを両方式で実行し、各シナリオの分布から中央値・p95などを算出する。Soakの各実行は108,000計測フレームであり、固定刻みの60 Hzに換算すると30分に相当する。これらの条件とWarm-upの詳細は付録Eに記載する。

表6-3は評価に用いた共通イベント列の内容を要約したものである。設計上の名称や単独実行用の分類との違いは付録I.3に示す。

**表6-3　評価シナリオ18種類（生成されたイベント列）**

| **S01～S09**       | **S10～S18**         |
|--------------------|----------------------|
| S01 全静的指定     | S10 風の停止         |
| S02 Root平行移動   | S11 局所編集2回      |
| S03 Root回転       | S12 Collider＋風変化 |
| S04 移動後の急停止 | S13 Repair Storm     |
| S05 頭部回転       | S14 全動的指定       |
| S06 RootのTeleport | S15 全静的指定       |
| S07 Collider接近   | S16 静的／動的の切替 |
| S08 接近＋局所編集 | S17 近距離＋全動的（容量5%） |
| S09 強風           | S18 遠距離カメラ     |

<a id="chapter-6-2"></a>
### 6.2　公平性と検証手続き

原記録の45ペアすべてで入力Hash、物理イベントHash、保存元パスを除いた生成済みイベント列が一致した。90件の実行結果の要約を照合し、45ペアでイベント適用件数が一致した。全90件でシナリオ検査の失敗は0件であり、指定アセットの読込みと方式設定の一致、表示10万本、解像度1920×1080を確認した。最終検証と固定解像度検査も90件すべて合格した。これらは指定入力と実行時集計値の整合性を裏付けるが、Solver直前の物理入力の全フレーム照合とは区別する（付録E.4、I.3）。

S11の元の定義は名称と説明が異なるが、正式評価用タイムラインには局所編集イベントが2件含まれる。全18条件について生成イベントの種類・件数を照合した（付録I.3）。

Pの各フレームで部分経路が実際に使用されたかを、Block再利用、Active Payload、Follower Dirty区間、Render Dirty区間、Fallback理由、GPU Pass別時間と対応付けて評価する。Qualityでの位置誤差や異常記録は性能目標の達成状況とは分けて扱う。Final Gate PASSは計測上の検証手続きの合格であり、H1～H5やリアルタイム性能の達成を意味しない。

<a id="chapter-7"></a>
## 第7章　実験結果

<a id="chapter-7-1"></a>
### 7.1　処理時間と60 FPS予算

保存された正式Performance記録では、18シナリオにおけるフレーム時間中央値のシナリオ平均がB0で6.9432 ms、Pで10.0587 msであり、Pは3.1155 ms（約44.9%）長かった。フレーム時間p95のシナリオ平均はB0が7.3659 ms、Pが26.0901 ms（約254.2%増）であった。60 FPS相当の16.6667 ms以内に収まったフレーム割合はB0が99.959%、Pが65.168%であり、Pは正式条件で目標性能を達成しなかった。

主要値の比較として、中央値平均とp95平均はいずれもPがB0より大きく、60 FPS予算内割合はPが低かった。これらの内訳と18シナリオ別の測定値は付録Fの表F-2、表F-3に示す。

![図7-1　B0／Pのフレーム時間比較](assets/figure-7-1.png)

図7-1　B0／Pのフレーム時間比較

**表7-1　追加性能指標（18条件平均および最大値）**

| 指標 | B0 | P |
|---|---:|---:|
| 平均FPS | 142.94 | 75.38 |
| p99 [ms] | 10.3456 | 27.3096 |
| 予算超過率 [%] | 0.041 | 34.832 |
| 最大 [ms]（全条件） | 96.7003 | 176.7537 |
| 50 ms以下（条件数） | 17/18 | 11/18 |
| 100 ms超 [件] | 0 | 4 |

**表7-2　正式Performanceの主要測定結果**

| **指標・集計単位**               | **B0**   | **P**     |
|----------------------------------|----------|-----------|
| Frame中央値の18条件平均 \[ms\]   | 6.9432   | 10.0587   |
| Frame平均の18条件平均 \[ms\]     | 6.9958   | 13.2884   |
| Frame p95の18条件平均 \[ms\]     | 7.3659   | 26.0901   |
| 16.6667ms以内の割合 \[%\]        | 99.959   | 65.168    |
| Private Memoryピーク平均 \[MiB\] | 8,171.34 | 10,626.38 |

p95はB0で7.2999～7.4477 ms、Pで25.9433～26.2342 msであった。全18ペアでPの平均時間とp95がB0を上回り、p95のペア差は18.4983～18.9148 msであった。Pは全18条件で予算内割合・超過率・p95・p99の共通基準を満たさず、平均FPSは両方式とも全条件で基準を達成した。各方式108,000フレームのうち予算超過はB0が44、Pが37,619フレームである。最大値はB0 96.7003 ms（S15）、P 176.7537 ms（S16）、100 ms超はB0 0、P 4フレームであった（付録I.2）。

<a id="chapter-7-2"></a>
### 7.2　メモリと実行経路

Performanceの各シナリオのピークを平均したProcess Private MemoryはB0が8,171.34 MiB、Pが10,626.38 MiBであり、Pの方が2,455.04 MiB（約30.0%）多かった。Working Setは2,809.98から4,751.31 MiB、DXGI Local Usageは4,468.49から4,856.46 MiBへ増加した。動的情報を論理的に減らすという設計意図は、予約済み管理バッファを含むシステム全体の省メモリ効果としては確認できなかった。

正式PerformanceのP記録ではused_full_dynamicが100%、Dynamic Groupの平均が507,914.44／508,000であった。全16,000 Blockと508,000 GroupがDirtyで、Static Reuse試行は0である。すなわち、局所再利用による節約を期待した機構が、少なくともこの正式測定では実質的に働いていなかった。Microtypeは局所保存形式の容量が半分という値を示したが、復号の専用カウンタは0であり、他の関連機構にも無効設定や専用カウンタ0が見られた。

GPU Hair Timeの中央値の18条件平均はB0が6.8720 ms、Pが11.2670 ms、p95の平均はそれぞれ7.3836 ms、22.2815 msであった。これらはFrame Timeとは計測対象が異なるため、二つの差分を単純に加減算しない。またMicrotypeの容量差やGeneric Repairの成功カウンタは、専用復号や検証済み修復の証拠と同義ではない。Physics IslandsとRod Repairの専用経路は正式P条件では無効であり、機構固有の効果をこの統合結果に帰属できない。

<a id="chapter-7-3"></a>
### 7.3　安全性、長時間測定と評価の範囲

正式評価90実行においてNaN・Inf・Fatal Failure・致命的整合性問題・再現性評価上の問題は0件であった。Quality Outcome Issue 139件を90件の検証ファイルと照合したところ、性能基準未達131件、GPU温度幅・クロック低下8件であった。45実行（B0：5、P：40）で発生し、実行IDと判定コードの重複は0件である。139件は形状破綻の件数ではない（付録I.4）。

品質評価Pの108,000記録行のうち部分経路は1,034行（0.957%）、静的再利用は0であった。非ゼロ位置RMSEの中央値は0.008015 mm、最大RMSEは0.105774 mm、最大位置誤差は7.93073 mm（S14、計測元フレーム4320等）であった。実行サマリー90件では衝突候補数がすべて0、衝突見逃し数と静動境界最大誤差は未取得（null）であり、衝突・境界品質の定量評価には別の測定が必要である。長時間測定のPrivate Memory変化量はPのS01で＋4.91 MiB/min、S13で＋4.65 MiB/minであった（付録F、I.4）。

<a id="chapter-8"></a>
## 第8章　考察

<a id="chapter-8-1"></a>
### 8.1　性能改善が成立しなかった条件

性能評価Pでは全動的経路使用率100%、全Block・全GroupがDirty、静的再利用試行0回であり、動的Group数の平均は507,914.44（99.983%）であった。設計が想定した局所計算の削減は発生しなかった。p95のペア差が全18条件で18.50～18.91 msに集中したことは、シナリオ固有の入力だけでなく共通経路・管理負荷を調べる必要があることを示す。

測定コミットのC++実装では全動的経路を選ぶと提案経路の初期化済みフラグを解除し、次の部分処理で全Groupの動的状態と再利用履歴を初期化する。静的判定には連続8フレーム等の条件があり、復帰と再初期化が繰り返されると再利用条件を満たしにくくなる（付録C.11、I.5）。性能評価Pの108,000行では全行で容量超過カウンタが正（253,911～482,514）であり、全動的要求は1であった。回収元フレームで重複を除いた54,000件でも同様である。標準Payload容量は254,000 Group分（S17では25,400）。容量不足と高い動的率は全動的経路の選択条件に合致するが、個別の分岐理由コードがなく、各要因の寄与は分離できない。

| 指標（平均、ms） | B0 | P |
|---|---:|---:|
| 総フレーム時間 | 6.9958 | 13.2884 |
| 動的Solver GPU時間 | 4.8531 | 6.2523 |
| Follower再構築 GPU時間 | 1.6267 | 1.6061 |
| CPU simulationMilliseconds | 0.1153 | 10.3660 |

性能評価216,000フレームのCSVによれば、総フレーム時間差は＋6.2927 ms、動的Solver GPU時間差は＋1.3992 ms、Follower再構築差は−0.0206 msである。CPU・GPU計測区間は重複し、分類・描画準備などの専用計測時間は0のみが記録されているため、個別処理費用に差分を割り振れない。管理・同期・再初期化の分離計測が必要である（付録I.5）。

メモリについても予約済みPool、Owner配列、静的Cache、Dirty List、Followerと描画用Bufferなどが必要となる。正式Pではほぼ全GroupがDynamicであり、総メモリ使用量は増加した。Private Memory増分2,455.04 MiBを個々のGPUバッファ使用量に直接対応付けることはできない。CPU側の確保量とGPU側の予約・使用量の計測が必要である。

<a id="chapter-8-2"></a>
### 8.2　仮説との対応と新規性

H1は正式測定で局所計算削減が観測されなかったため有効性を実証できず、H4もReuse試行0で詳細判定省略を実証できなかった。H2はMicrotype局所レコード容量の差と全体メモリ増加を区別し、総量削減は未達と判定する。H3はDirty Range伝播とFollower局所処理の実装はあるものの、全点参照解との品質比較やEnd-to-Endの節約が確認されていない。H5は全動的への切替は観測されたが、Pの時間悪化を抑える効果は確認できない。ここで「実証できなかった」と「原理的に成立しない」を混同しない。

本研究の新規性として位置付けられるのは、固定コアと動的付加データ、Block単位の判定、Follower・描画への区間伝播、安全側への復帰を一体的な実行時管理として設計した点である。性能改善の有無はその設計上の着想と分離して報告する。外部の先行研究との直接性能比較がないことも含め、検証可能な主張の範囲を限定する。関連機構ごとの詳細な考察は付録A、G、Iに示す。

**表8-1　研究仮説と正式記録に基づく評価**

| **仮説** | **主要な観測**            | **評価上の結論**     |
|----------|---------------------------|----------------------|
| H1       | 全動的100%・局所節約なし  | 削減の実証なし       |
| H2       | Pの総メモリ増加           | 総容量の削減未達     |
| H3       | 伝播コードは存在          | 品質・時間の検証不足 |
| H4       | 全Block Dirty・Reuse試行0 | 判定省略を実証せず   |
| H5       | 全動的へ復帰・Pの方が遅い | 悪化抑制を実証せず   |

この表は、各機構の一般的な有効性を否定するものではない。今回の正式条件では局所性が使われなかったため、特定機構の潜在的効果を識別する実験が成立していないという意味である。逆に、統合方式Pの性能が既存方式B0より悪かった事実は、そのまま報告すべき観測結果である。研究としての貢献は、設計した機構、実装経路、実際の計測結果、未検証の因果関係を明確に分けた点にある。

<a id="chapter-9"></a>
## 第9章　限界と今後の課題

<a id="chapter-9-1"></a>
### 9.1　現段階の限界

第一の限界は、SG-APTが想定する静的再利用や局所更新の利益が、正式Performance記録で成立していないことである。第二に、B0とPの入力イベントは共通化されていても、45ペアの共通イベント列の一致は確認されたが、実際のSolver直前の物理入力の独立した全フレーム照合が未了である。第三に、局所編集から最初の表示更新までの応答時間、Followerの全更新参照解との誤差、各GPU Passの費用の帰属が十分に測定されていない。測定環境は1台のGPU、原則1種類の乱数シードで、各条件の実行回数は1回に限られるため、一般化には反復評価が必要である。

また、Microtypeの復号、Physics Islands、Rod Repairの専用機構、GPU-Residentの専用タスクなどには、実行記録が0または無効だったものがある。これらを正式Pの増減に直接結び付けることはできない。Fatal Failureが観測されなかったことも、未使用の静的再利用・修復経路の安全性まで証明するものではない。

<a id="chapter-9-2"></a>
### 9.2　優先する再評価

再評価の第一段階では、完全静止、単一Guide編集、Collider接近など局所状態を制御できる入力を用い、Block証明、Static Reuse、Dynamic Payloadの所有、Dirty Range伝播が実際に発生したかをフレーム単位で確認する。切替理由と状態の再初期化、Payload容量、静止判定条件との関係も確認する。第二段階では、全Followerを再構築した参照解と、位置・境界・衝突・時間依存運動の差を比較する。第三段階ではPayload不足、Version不一致、接触などの危険条件でFallback後の品質を確認する。

これらの正当性が成立した後、正式ペアで実適用物理入力をフレームごとに一致させ、分類、Block判定、Payload管理、Guide Solve、Follower再構築、Render Cache更新の各GPU Passの処理時間とCPU側管理時間を分離計測する。機構別アブレーションでは有効化した機構が実行されたことをCounterで確認し、16.6667 ms予算内割合、p95、全体メモリ、参照品質の改善を再評価する。未実施の再測定結果を本研究の達成事項には含めない。手順と成立条件は付録Hに示す。

<a id="chapter-10"></a>
## 第10章　結論

<a id="chapter-10-1"></a>
### 10.1　研究の成果

本研究では、10万本の表示ストランドを対象とするGuide/Follower型HairSystemに対して、線分単位の状態管理、静的形状の再利用判定、動的付加データの所有管理、Followerおよび描画までの変更区間伝播、全動的処理への復帰を組み合わせるSG-APTを設計・実装した。さらに、処理経路を示すカウンタと性能・安全性指標を使い、方式の実行状況を検証できる基盤を整えた。

<a id="chapter-10-2"></a>
### 10.2　評価から得られた知見

本研究は、髪の線分単位で動的状態と形状の再利用を管理し、その判断をFollower・描画の更新に結び付けるSG-APTを設計・実装した。正式性能評価では、Pのp95の18条件平均は26.0901 msで、B0の7.3659 msを上回り、安定した60 FPSと総メモリ削減を達成しなかった。Pにおける全動的経路の使用率が100%、静的再利用の回数が0回であったことに加え、全記録行で容量超過と全動的処理要求が確認されたことは、局所再利用の成立条件が満たされなかったことを示す。

この評価から、局所更新の経路を備えることだけでは総処理時間の削減につながらず、動的状態の容量、静的判定履歴の継続、後続処理の更新範囲、処理経路の管理に伴う負荷を一体として検証する必要があるという知見を得た。各機構の独立した効果や局所再利用時の品質は未実証であり、改善に向けて、第9章で示した段階的な再評価を行う。

<a id="references"></a>
## 参考文献

[1] M. Müller et al., “Position Based Dynamics,” Journal of Visual Communication and Image Representation, vol. 18, no. 2, pp. 109–118, 2007. doi: [10.1016/j.jvcir.2007.01.005](https://doi.org/10.1016/j.jvcir.2007.01.005).

[2] M. Macklin et al., “XPBD: Position-Based Simulation of Compliant Constrained Dynamics,” Proceedings of the 9th International Conference on Motion in Games, pp. 49–54, 2016. doi: [10.1145/2994258.2994272](https://doi.org/10.1145/2994258.2994272).

[3] M. Bergou et al., “Discrete Elastic Rods,” ACM Transactions on Graphics, vol. 27, no. 3, Article 63, 2008. doi: [10.1145/1360612.1360662](https://doi.org/10.1145/1360612.1360662).

[4] J. Hsu et al., “Stable Cosserat Rods,” Proceedings of the ACM SIGGRAPH 2025 Conference Papers, Article 75, pp. 1–10, 2025. doi: [10.1145/3721238.3730618](https://doi.org/10.1145/3721238.3730618).

[5] H. Nguyen et al., “Hair Animation and Rendering in the Nalu Demo,” in GPU Gems 2: Programming Techniques for High-Performance Graphics and General-Purpose Computation, M. Pharr, Ed., Addison-Wesley, ch. 23, pp. 361–380, 2005.

[6] Advanced Micro Devices, Inc. (AMD), “TressFX,” AMD GPUOpen. https://gpuopen.com/tressfx/.

[7] Epic Games, “Hair Rendering and Simulation in Unreal Engine,” Unreal Engine Documentation. https://dev.epicgames.com/documentation/unreal-engine/hair-rendering-and-simulation-in-unreal-engine?lang=ja.

[8] G. Daviet, “Interactive Hair Simulation on the GPU using ADMM,” Proceedings of the ACM SIGGRAPH 2023 Conference, 2023. doi: [10.1145/3588432.3591551](https://doi.org/10.1145/3588432.3591551).

[9] J. A. Amador Herrera et al., “Augmented Mass-Spring Model for Real-Time Dense Hair Simulation,” Proceedings of the IEEE/CVF International Conference on Computer Vision (ICCV), pp. 11339–11347, 2025. doi: [10.1109/ICCV51701.2025.01055](https://doi.org/10.1109/ICCV51701.2025.01055).

[10] M. Li et al., “Incremental Potential Contact: Intersection- and Inversion-free, Large-Deformation Dynamics,” ACM Transactions on Graphics, vol. 39, no. 4, Article 49, 2020. doi: [10.1145/3386569.3392425](https://doi.org/10.1145/3386569.3392425).

[11] M. Li et al., “Codimensional Incremental Potential Contact,” ACM Transactions on Graphics, vol. 40, no. 4, Article 170, 2021. doi: [10.1145/3450626.3459767](https://doi.org/10.1145/3450626.3459767).

[12] R. A. Rosu et al., “Neural Strands: Learning Hair Geometry and Appearance from Multi-View Images,” Computer Vision – ECCV 2022, Springer, pp. 73–89, 2022. doi: [10.1007/978-3-031-19827-4_5](https://doi.org/10.1007/978-3-031-19827-4_5).

[13] Z. Wang et al., “NeuWigs: A Neural Dynamic Model for Volumetric Hair Capture and Animation,” Proceedings of the IEEE/CVF Conference on Computer Vision and Pattern Recognition (CVPR), 2023. https://ziyanw1.github.io/neuwigs/.

[14] T. Stuyck et al., “Quaffure: Real-Time Quasi-Static Neural Hair Simulation,” Proceedings of the IEEE/CVF Conference on Computer Vision and Pattern Recognition (CVPR), 2025. Preprint: arXiv:2412.10061 (2024).

[15] G. W.-C. Lin et al., “Neuralocks: Real-Time Dynamic Neural Hair Simulation,” 2025. https://arxiv.org/abs/2507.05191.

[16] J. X. Zhang et al., “HairFormer: Transformer-Based Dynamic Neural Hair Simulation,” 2025. Preprint: arXiv:2507.12600.

[17] X. Wang et al., “AGIPC: Adaptive In-Solve Algebraic Coarsening for GPU IPC,” SIGGRAPH, 2026. doi: [10.1145/3799902.3811199](https://doi.org/10.1145/3799902.3811199).

[18] D. Guo et al., “Heterogeneous Subspace Corrections for GPU Deformable Multibody Dynamics,” ACM Transactions on Graphics, 2026.

[19] J. E. Zhang et al., “Progressing Level-of-Detail Animation for Volumetric Elastodynamics,” ACM Transactions on Graphics, 2026.

[20] A. Shi et al., “Curvature Space Editing of Highly-Coiled Hair,” SIGGRAPH, 2026. https://alvin.pizza/curvatureSpaceEditing/curvatureSpaceEditingShi2026.pdf.

[21] H. Luo et al., “HairGPT: Strand-as-Language Autoregressive Modeling for Realistic 3D Hairstyle Synthesis,” SIGGRAPH, 2026. doi: [10.1145/3811350](https://doi.org/10.1145/3811350).

[22] Y. Shen et al., “HairLRM: Strand-based Hair Modeling via Large Reconstruction Models,” SIGGRAPH, 2026. https://arxiv.org/html/2606.15238v1.

---

[技術補足資料（Appendix A～I）を見る](appendix/README.md)
