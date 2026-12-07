**卒業論文**

# 高密度髪シミュレーションにおける適応的なGPU更新管理の研究

Guide/Follower方式を対象とするSG-APTの設計・実装・評価
(現在この論文は教授による審査が行われており、フィードバックが出た場合、修正を行なっているため、就職活動の選考中に論文・付属資料の修正が行われる可能性があります)。

提出年度：2027　　指導教員：斎藤直宏(現在、こちらの論文を審査中)  
  
大学・学部・学科：東京国際工科専門職大学・ 工科学部・デジタルエンタテイメント学科
  
氏名：松野恭成

---

> **GitHub閲覧用案内**：このREADMEは論文本編です。実装・数式・全シナリオ・限界と改良計画の詳細は[技術補足資料（Appendix A～H）](appendix/README.md)を参照してください。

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
| 正式評価 | 70.32、単一 HairSystem.exe、B0/P 各45回 |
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

---

<a id="chapter-1"></a>
## 第1章　はじめに

<a id="chapter-1-1"></a>
### 1.1　研究背景と課題

ゲーム、映像、仮想空間における三次元キャラクターの髪は、頭部の移動、風、外部物体との接触、利用者による形状編集に応じて変化する。髪を多数の粒子列として計算すると見た目の自由度は高い一方、計算点と描画点の増大に伴い、物理計算と表示用データ更新の両方が負荷となる。60 FPSの画面更新を想定する場合、1フレームの予算は16.6667 msであり、髪に使える時間はその一部に限られる。

代表となる髪を物理計算し、周囲の髪をその結果から生成するGuide/Follower方式は、表示本数に比べて物理計算対象を抑えられる。しかしGuideの毛先のような狭い範囲だけが動いても、Followerの再構築や描画用位置のコピーが全体に及ぶ場合がある。物理計算の一部を省略しただけでは、髪システム全体を高速化できないという点が本研究の出発点である。

<a id="chapter-1-2"></a>
### 1.2　目的と研究の範囲

本研究の目的は、高密度なGuide/Follower型髪システムにおいて、局所的に更新を要する領域と安全に再利用できる領域を区別し、Guideの物理計算、Followerの再構築、描画用データの反映を一連の処理として管理する仕組みを設計・実装し、その効果と限界を評価することである。中心となる提案はGPU常駐型セグメントグループ適応ペイロード表現（SG-APT）であり、既存物理ソルバに代わる新しい力学モデルの提案ではない。実際の評価では、動作経路・品質・処理時間・メモリを区別して検証する。

SG-APTは、線分対応の状態管理、静的再利用の条件判定、必要時のみ有効な動的情報、GuideからFollower・描画への変更範囲伝達、および全動的処理への復帰を組み合わせる。研究上の意義はこれらの機構を統合する設計と、その実行実態を確認できる評価基盤にある。実装したこと、局所処理が実行されたこと、品質を維持したこと、処理時間が短縮したことは同義ではなく、別々に判定する。

<a id="chapter-1-3"></a>
### 1.3　研究上の貢献と論文の構成

本論文は、研究背景、先行研究との位置づけ、問題設定と仮説、提案手法、実装、評価方法、結果、考察、限界、結論の順に論証する。数式の導出、実装コード上の構造、全シナリオの数値および再現性の細目は付録A～Hへ分離し、本文から関連付録を参照する。この構成によって、本文だけで研究の結論を確認でき、技術的な再検証には付録を使用できるようにする。

本研究の貢献は、（1）Guide線分対応の固定識別単位と必要時の動的付加データ、Block単位の再利用判定を統合した実行時管理方式を設計したこと、（2）Guideの変更範囲からFollower再構築・描画Cache更新へ至る実装経路と、その利用実態を測る手段を整えたこと、（3）正式比較で期待した局所再利用が使われず性能が悪化した事実を、実行カウンタと対応付けて検証可能な形で示したことである。（1）（2）は設計・実装上の成果であり、（3）は得られた評価上の知見である。いずれも高速化の達成や一般的な安全性の証明を意味しない。

<a id="chapter-2"></a>
## 第2章　関連研究

<a id="chapter-2-1"></a>
### 2.1　関連研究の全体像と本研究の位置づけ

高密度髪の実時間処理に関する既存研究は、主に（a）髪をどのような物理モデルで表現・計算するか、（b）多数のストランドをどのように効率よく表示するか、（c）接触や変形の品質をどのように保つか、（d）計算量を状況に応じてどのように適応させるか、という異なる課題を扱ってきた。Position Based Dynamics（PBD）\[1\]とXPBD\[2\]は粒子・拘束による実時間の変形計算、Discrete Elastic Rods\[3\]とStable Cosserat Rods\[4\]は細線の曲げやねじれを扱う基盤である。これらが動的領域の形状を「どのように解くか」を扱うのに対し、本研究は同じ髪の中で「いつ、どこに動的計算とその状態量を割り当てるか」を対象とする。

大量表示の側面では、Nalu Demo\[5\]、TressFX\[6\]、Unreal Engineの技術資料\[7\]がGPU処理とGuide/Follower型の実用構成を示す。さらに、ADMMを用いたGPU髪シミュレーション\[8\]や拡張Mass-Springによる高密度髪計算\[9\]は、Solverそのものの処理効率を高める方向である。一方、Guideの一部だけが変わっても、Follower全体の再構築と描画用データ更新が広い範囲で発生すれば、物理Solverの節約は総フレーム時間に直結しない。本研究ではGuideからFollower、表示用Cacheまでを一つの更新経路として扱い、その実行時間とデータ移動の両方を評価する。

接触・安全性の研究としてIPC\[10\]とCodimensional IPC\[11\]を参照する。ただし本研究は両手法と同等の非貫通保証を実装するものではない。静的形状を過去の値から再利用する場合、Root、Collider、外力、Topology、編集、依存関係の変化を見落とさず、安全が確認できなければ動的経路へ戻す必要がある。適応計算の側面ではAGIPC\[17\]、GPU変形体の部分空間修正\[18\]、段階的LOD\[19\]が、局所状況に応じて処理する計算表現を変える。こうした既存の適応処理とSG-APTが異なるのは、固定したGuide内部の索引を保ち、Dynamic Payloadの所有と寿命、再利用の有効性、後段へのDirty区間の伝達を一体的に扱う点にある。

本研究が単独の新規性として主張しない要素は、GPUによる並列物理、Guide/Follower方式、Sleeping、Cacheの再利用、局所更新、LOD、適応的な計算量制御それ自体である。提案の位置づけは、既知のSolverと描画処理を前提に、固定Core・Optional Dynamic Payload・Block Certificate・Versioned Cache・Follower/Render Dirty Range・Fallbackを組み合わせた実行時の管理構造にある。ただし各機構の設計・接続が存在することは、それらの正式測定での利用や効果を保証しない。実測での成立・未成立を明確に分けることが本論文の比較上の前提である。

<a id="chapter-2-2"></a>
### 2.2　物理モデル・GPU髪処理と接触安全性

PBD\[1\]・XPBD\[2\]は拘束条件に基づく位置更新を扱い、Discrete Elastic Rods\[3\]・Stable Cosserat Rods\[4\]は細長い構造の変形モデルを扱う。Nalu Demo\[5\]・TressFX\[6\]・Unreal Engine\[7\]はGPUでの髪の計算と大量表示の実用的な参照例であり、ADMM\[8\]と拡張Mass-Spring\[9\]は髪の動的計算の高速化を目的とする。SG-APTはこれらのSolver自体を置換せず、同じ制約条件の計算を行う領域と、その結果を表示へ伝える範囲を管理する。なお企業の実装資料\[6\]\[7\]は査読論文とは区別して引用する。

IPC\[10\]とCodimensional IPC\[11\]は接触処理の安全性を考えるための参照点である。SG-APTの静的Cacheは、入力Versionや衝突余裕が変化した場合に使い続けてはならない。しかし、本研究で実装した判定はIPCと同等の連続衝突や交差回避を保証するものではない。再利用候補を除外した後の動的処理や、共有点の更新結果を含めた品質確認が必要である。この差を明記して、既存研究の保証と本研究の安全側復帰を混同しない。

<a id="chapter-2-3"></a>
### 2.3　適応的GPU計算と局所編集

AGIPC\[17\]は接触Solver内部の代数的粗視化、Heterogeneous Subspace Corrections\[18\]は変形体の部分空間の使い分け、Progressing Level-of-Detail Animation\[19\]は物理解像度の段階的変更を中心とする。いずれもGPU上で局所状態に応じた計算量制御を扱う点で重要だが、SG-APTは物理自由度やSolverの解法を基本的に変えず、Guideの各Groupが保持する動的情報とその有効期間、後続処理への更新伝達を管理する。またCurvature Space Editing of Highly-Coiled Hair\[20\]は局所編集の入力側に関わり、編集点から影響するGuide・Follower・描画更新範囲が異なることを考える際の参照点である。

ニューラル髪の生成・復元・動的予測\[12\]～\[16\]\[21\]\[22\]は本研究と計算対象が異なるため、付録A.8で技術上の差分を整理する。表2-1には、関連研究ごとの主要対象とSG-APTの扱う範囲を示した。論文\[1\]～\[22\]の書誌事項には未確認項目も残るため、原典情報の確定と技術内容の関連性評価は区別する。既存研究に同一の機構が世界的に存在しないと断定するものではなく、調査範囲で比較可能な差分として述べる。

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

本研究のHairSystemは、物理計算するGuide 4,000本と、各Guideを参照して生成するFollower 24本ずつからなる。よってFollowerは4,000×24＝96,000本、表示ストランド総数は4,000×(1＋24)＝100,000本である。各ストランドは128点で構成し、Guideの物理計算点は4,000×128＝512,000点、Followerの表示点は96,000×128＝12,288,000点となる。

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

**表3-1　研究仮説と実証に必要な観測値**

| **仮説** | **検証する機構**       | **成立に必要な証拠**        |
|----------|------------------------|-----------------------------|
| H1       | 局所Groupの抽出        | 対象削減と品質の維持        |
| H2       | 動的Payloadの分離      | 実使用数と総メモリの区別    |
| H3       | Follower・描画の局所化 | 参照形状・書込み量・GPU時間 |
| H4       | Block Certificate      | 再利用成立・詳細判定減少    |
| H5       | 全動的への切替         | 切替理由・費用・品質の確認  |

各仮説には必要な観測機会がある。再利用が一度も起きなければH1やH4の潜在的な効果を棄却できず、観測条件では有効性を実証できなかったと判断する。同じく、H5は全動的へ戻ったという記録だけで成立せず、切替前後の処理時間や追加管理費用の比較を要する。この区別を評価解釈の基本方針とする。

<a id="chapter-4"></a>
## 第4章　提案手法

<a id="chapter-4-1"></a>
### 4.1　SG-APTの基本構造

SG-APTはGuideの各線分に対応するSegment Groupを基本の状態管理単位とする。GroupはGuide番号、線分位置、隣接関係、状態などを識別する固定コアを持ち、物理計算に必要な前位置、速度、拘束・接触の補助情報を動的付加データ（Dynamic Payload）として分離する。静的なGroupについても固定コアは保持するが、動的Payloadの所有は必要条件に応じて変える。これによって、識別情報を再配置せずに局所的な動的状態を扱う。

多数のGroupを毎フレーム個別判定すると管理負荷が増すため、最大32 Groupを一つのBlockとしてまとめる。Block Descriptorには再利用に必要な版番号、Dirty理由、衝突余裕、期限などを保持する。Block Certificateとは、その情報と現在の入力が整合するときにだけGroupの詳細判定を省略できる、条件付きの再利用判定である。未来の運動を数学的に保証する証明ではない。

![図4-1　Groupの再利用・更新判断とFollowerへの伝播（模式図）](assets/figure-4-1.png)

図4-1　Groupの再利用・更新判断とFollowerへの伝播（模式図）

管理対象のGroup数をN、固定コアの大きさをC、動的情報の大きさをD、有効な動的Group数をN_dとすれば、論理上の有効状態量は M_active = NC + N_dD と表せる。全Groupに動的情報を持たせる場合の N(C+D) との差は (N−N_d)D である。ただし、予約済みPayload Pool、Static Cache、Owner配列、作業一覧、Followerや描画用バッファの実確保量はこの式に含まれない。従って「動的Payload所有数の削減」と「GPUの実使用メモリ量の削減」は別の仮説である。詳細な構造と不変条件を付録Cに示す。

<a id="chapter-4-2"></a>
### 4.2　更新対象の伝播と描画への反映

Guideの更新区間（Guide Dirty Range）は、各Groupが現在も再利用できるかを判定して作成する。具体的には、動的計算中（Dynamic）、修復中（Repair）、強制再計算（ForcedDynamic）、無効状態（Invalid）、Root変換を反映する状態（StaticTransform）のGroup、およびDirtyフラグが残るGroupを候補とする。一方、入力の版番号が一致し、接触余裕や再利用条件を満たす静的Groupは保存形状の再利用候補となる。Root、風・外力、Collider、編集、Topology、依存関係に変更があれば、対応するBlock・Groupの候補を広げ、再利用条件を再検査する。

変更が必要な線分区間を親Guideと結び付くFollowerへ伝え、境界の影響を考えて区間を拡張する。Followerは親Guideの変形だけでなく、元形状、追従係数、束化、時間依存運動、慣性、衝突補正も利用する。このためGuideが静的でもFollowerまで常に更新不要になるとは限らず、判断できない場合は広い範囲を更新する。詳しい状態遷移と閾値は付録Cに示す。

更新済み位置を画面へ反映するため、Persistent Render Cacheに変更区間を伝える。現行の部分描画経路ではGuideの全512,000点を毎フレームコピーし、Followerについては全12,288,000点に対応するGPUスレッドを起動した上でDirty範囲内だけを書き込む。従って現行実装が主に省けるのは書込み量であり、判定用スレッドの起動数ではない。GPU時間の短縮は実測により別途確認する。

例えば、128点のGuideの点60～64を編集し、影響線分を59～64と判定したとする。境界余裕を前後1線分ずつ加えると、Followerの候補線分は58～65、候補点は58～66の9点となる。Follower 24本では24×9＝216点であり、24本を全128点更新する3,072点より候補が少ない。なお、216点は更新候補数であり、実際の座標変更数やGPUスレッド数ではない。Follower固有の運動による区間外の変化も別途考慮する。

<a id="chapter-4-3"></a>
### 4.3　状態管理の安全条件と全動的経路

再利用の判定には静止の度合いだけでなく、Root、外力、Collider、編集、接続構造、依存関係の版番号を使う。動的PayloadはOwner・Version・Generationなどの照合と退役・再利用時点の管理によって、古い参照や二重所有を防ぐ。共有粒子については複数Groupの候補から一つの結果を決定する処理を用意する。条件を検証できない場合は動的計算、修復、または全動的経路へ復帰する。

全体の動きが大きい場合、部分管理の分類・列挙・Payload操作がSolverの削減量を上回る可能性がある。そのため実装には動的Group比や過去の処理時間を参照した全動的への切替がある。ただし切替時の再初期化などの費用が残る可能性があるため、「高速経路」という呼称自体は高速化の測定結果を意味しない。判定閾値、状態遷移表、所有不変条件、区間伝播式は付録Cに示す。

SG-APTが安全性を保つためには、過去の状態を有効と認めるVersionや接触条件の判定、隣接Groupが共有する点の一意な解決、PayloadのOwner・Generationの整合、および再利用条件が崩れた場合のFallbackが必要である。他方、これらの追加処理は高速化の利益を相殺し得る。したがって性能比較では、Guide Solverだけでなく、状態分類、証明情報生成、一覧化、Follower再構築、Render Cache更新の費用を含める。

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
### 5.2　Followerと描画実装上の注意

通常のFollower全点生成とPの部分更新用Follower生成では、参照するデータ、係数、更新条件が一致しない部分がある。後者は親Guideの変形とFollower固有の元形状を合成し、時間依存の揺らぎ、慣性、衝突補正を適用する。Dirty区間外では位置を維持するため、全点再構築と同じ形状が得られるかは独立に検証する必要がある。処理関数名および計算順序の詳細は付録Dに記す。

実装にはSG-APTの周辺設計としてMicrotype、Mode Allocation、Physics Islands、Rod Repair、GPU-Resident Runtimeも存在する。これらはそれぞれ、局所データ表現、処理モードの割当て、局所物理領域の構成、修復処理、GPUタスク実行を支援する機構であり、SG-APTという中核のデータ型・状態管理と同一ではない。実装ファイルの存在、Shaderのロード、正式計測中のDispatch、参照解との品質一致、性能効果は段階的に別々の証拠を要する。各機構の定義・接続と実行証拠は付録D、正式測定での使用状況は付録Fに分けて記載する。

正式なP条件では、Microtype専用復号カウンタは0、Physics IslandsとRod Repairは無効、GPU-Residentの専用タスクカウンタも0であった。したがって、これらの機構の独立した性能効果を方式Pの総フレーム時間差から推定することはできない。一方、SG-APT本体のGroup状態管理、全動的への経路選択、Follower・描画への更新伝播に関係するコードは確認されている。実際のフレームでどこまで使用されたかは第7章のTelemetryに照らして判定する。

**表5-1　処理段階と評価時の着眼点**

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

**表6-1　正式セッションの内訳（B0／P合計）**

| **区分**    | **実行数** | **評価目的**   |
|-------------|------------|----------------|
| Pilot       | 10         | 計測経路の成立 |
| Quality     | 36         | 形状・安全性   |
| Performance | 36         | 時間とメモリ   |
| Determinism | 4          | 反復再現性     |
| Soak        | 4          | 長時間安定性   |
| 合計        | 90         | 各方式45実行   |

記録された正式セッションの計測フレーム数は、Pilotが18,000、Qualityが216,000、Performanceが216,000、Determinismが24,000、Soakが432,000で、合計906,000フレームである。Performanceでは18シナリオを両方式で実行し、各シナリオの分布から中央値・p95などを算出する。Soakの各実行は108,000計測フレームであり、固定刻みの60 Hzに換算すると30分に相当する。これらの条件とWarm-upの詳細は付録Eに記載する。

表6-2には18種類の設計上の名称を示す。名称は想定入力の識別子であり、各フレームでその変化が期待どおり実際に適用されたことの証明ではない。正式比較で用いた共通イベント列と実適用入力の照合範囲は6.2節で述べる。

表6-2　評価シナリオ18種類の名称（設計上の条件）

| **S01～S09**       | **S10～S18**         |
|--------------------|----------------------|
| S01 全静的指定     | S10 風の停止         |
| S02 Root平行移動   | S11 局所編集2回      |
| S03 Root回転       | S12 Collider＋風変化 |
| S04 移動後の急停止 | S13 Repair Storm     |
| S05 頭部回転       | S14 全動的指定       |
| S06 RootのTeleport | S15 全静的指定       |
| S07 Collider接近   | S16 静的／動的の切替 |
| S08 接近＋局所編集 | S17 近距離＋全動的   |
| S09 強風           | S18 遠距離カメラ     |

<a id="chapter-6-2"></a>
### 6.2　公平性と検証上の留保

正式比較では同一のSeeded Timelineを用いる契約を採用し、P単独実行用の追加イベントを抑制する実装が存在する。元の記録にはイベントHashおよびFinal Gate PASSがあり、保存された検証手続き上の異常は報告されていない。ただし、B0とPでSolver直前に適用されたRoot、風、Collider、編集などの物理入力を全フレーム・全ペアで独立に再照合した証拠はそろっていない。従って保存値のB0/P差は観測上の比較として報告し、差の全てをSG-APT単体の因果効果と断定しない。付録E.4・E.13に必要な再照合条件を示す。

また、性能評価ではPと指定したフレームに部分経路が実際に使用されたかを判定しなければならない。Block再利用、Active Payload、Follower Dirty区間、Render Dirty区間、Fallback理由、GPU Pass別時間などを対応づけ、機構の存在と処理削減の証拠を区別する。Qualityでの位置誤差や異常記録は、性能の達成とは分けて扱う。全シナリオ、フレーム数、検証ルール、測定データの再監査手順は付録Eに記載する。

評価の成立は、ソフトウェアが完走したことと性能改善が確認されたことを区別する。正式セッションのFinal Gate PASSは計測上の検証を通過したという記録であり、H1～H5の成立や目標60 FPSの達成を意味しない。さらに、同一Seedのイベント列を用意したことと、Solverへ適用された外部入力が全フレームで独立に一致したことも区別する。今回の報告では後者の再照合が未了であるという留保を付け、結果を同一条件での厳密な因果推定と断定しない。

<a id="chapter-7"></a>
## 第7章　実験結果

<a id="chapter-7-1"></a>
### 7.1　処理時間と60 FPS予算

保存された正式Performance記録では、18シナリオにおけるフレーム時間中央値のシナリオ平均がB0で6.9432 ms、Pで10.0587 msであり、Pは3.1155 ms（約44.9%）長かった。フレーム時間p95のシナリオ平均はB0が7.3659 ms、Pが26.0901 ms（約254.2%増）であった。60 FPS相当の16.6667 ms以内に収まったフレーム割合はB0が99.959%、Pが65.168%であり、Pは正式条件で目標性能を達成しなかった。

主要値の比較として、中央値平均とp95平均はいずれもPがB0より大きく、60 FPS予算内割合はPが低かった。これらの内訳と18シナリオ別の測定値は付録Fの表F-2、表F-3に示す。

![図7-1　B0／Pのフレーム時間比較](assets/figure-7-1.png)

図7-1　B0／Pのフレーム時間比較

**表7-1　正式Performanceの主要測定結果（既存記録）**

| **指標・集計単位**               | **B0**   | **P**     |
|----------------------------------|----------|-----------|
| Frame中央値の18条件平均 \[ms\]   | 6.9432   | 10.0587   |
| Frame平均の18条件平均 \[ms\]     | 6.9958   | 13.2884   |
| Frame p95の18条件平均 \[ms\]     | 7.3659   | 26.0901   |
| 16.6667ms以内の割合 \[%\]        | 99.959   | 65.168    |
| Private Memoryピーク平均 \[MiB\] | 8,171.34 | 10,626.38 |

とくにp95はPで18シナリオすべて16.6667 msを上回っており、Pの時間的な安定性に課題が残る。平均フレーム時間の18条件平均はB0が6.9958 ms、Pが13.2884 msで、中央値より大きな差が現れた。この差は一部の長いフレームの存在を示唆するが、個別のGPUパスが原因であると結論するには、Source Frameに対応するパス別時間の解析が必要である。

<a id="chapter-7-2"></a>
### 7.2　メモリと実行経路

Performanceの各シナリオのピークを平均したProcess Private MemoryはB0が8,171.34 MiB、Pが10,626.38 MiBであり、Pの方が2,455.04 MiB（約30.0%）多かった。Working SetとDXGI Local Usageの主要指標もPで増加した。動的情報を論理的に減らすという設計意図は、予約済み管理バッファを含むシステム全体の省メモリ効果としては確認できなかった。

正式PerformanceのP記録ではused_full_dynamicが100%、Dynamic Groupの平均が507,914.44／508,000であった。全16,000 Blockと508,000 GroupがDirtyで、Static Reuse試行は0である。すなわち、局所再利用による節約を期待した機構が、少なくともこの正式測定では実質的に働いていなかった。Microtypeは局所保存形式の容量が半分という値を示したが、復号の専用カウンタは0であり、他の関連機構にも無効設定や専用カウンタ0が見られた。

GPU Hair Timeの中央値の18条件平均はB0が6.8720 ms、Pが11.2670 ms、p95の平均はそれぞれ7.3836 ms、22.2815 msであった。これらはFrame Timeとは計測対象が異なるため、二つの差分を単純に加減算しない。またMicrotypeの容量差やGeneric Repairの成功カウンタは、専用復号や検証済み修復の証拠と同義ではない。Physics IslandsとRod Repairの専用経路は正式P条件では無効であり、機構固有の効果をこの統合結果に帰属できない。

<a id="chapter-7-3"></a>
### 7.3　安全性、長時間測定と評価の範囲

正式90実行の保存集計では、NaN、Inf、Fatal Failure、Fatal Integrity Issue、Determinism Outcome Issueはいずれも0であった。一方、Quality Outcome Issueは139件と報告されている。この139件は致命的な数値異常139件や衝突貫通139件を意味するとは確認できず、元の分類には性能基準やハードウェア変動などの評価上の問題が含まれる。原ログ上の内訳と1件ごとの意味を再集計していないため、「品質面で問題なし」とも断定しない。区別した集計の説明は付録F.1に記す。

Static Reuse試行が0という条件でFalse Staticが0だったことは、再利用機構の一般的な安全性を証明しない。またSoakでのPのPrivate Memory変化率はS01が+4.91 MiB/min、S13が+4.65 MiB/minであり増加傾向を示したが、これだけから解放不能なメモリリークの存在は断定できない。入力の全フレーム照合、局所実行時のFollower参照解比較、Issueの内訳確認は未完了である。詳細な記録とシナリオ別結果は付録Fに示す。

<a id="chapter-8"></a>
## 第8章　考察

<a id="chapter-8-1"></a>
### 8.1　性能改善が成立しなかった条件

正式P記録では、全動的経路使用率100%、全16,000 Blockと508,000 GroupがDirty、Static Reuse試行0であった。これらは、静的再利用によるGuide計算の省略とBlock詳細判定の削減を、当該測定で確認できなかったという直接の証拠である。Pのp95がB0より大きいことは処理の長いフレームが多数含まれる結果と整合するが、状態分類、Buffer管理、全動的切替の再初期化、Follower更新、描画Cacheなどの個別費用を測定結果だけから分離できていない。

原因候補として、動的対象が広すぎること、Root・風・Collider等の変更によるVersion失効、再利用判定閾値と連続フレーム条件、全動的切替の費用、Follower・描画での全件Dispatchなどが挙げられる。ただし、これらは実行コードや条件から推定できる要因であって、正式ログで個別に支配的原因と同定されたものではない。例えばS15の契約名が「全静的」であっても、実際に適用された入力が全Groupを静止させたかは別の検証を要する。原因を確定するには、入力のフレーム別一致、分岐理由、GPU Pass別時間を同じSource Frameで再照合する必要がある。

実装上の状態量削減式 M_active = NC + N_dD が成立するとしても、予約済みPool、Owner配列、静的Cache、Dirty List、Followerと描画用Bufferの総確保量は別途必要である。正式Pではほぼ全GroupがDynamicであり、追加管理バッファの負担を下回るだけの静的領域が生じなかった可能性がある。ただし、メモリ増分2,455.04 MiBの内訳を各Bufferへ一意に割り振る計測は未了であるため、論理的なモデルと実使用メモリの双方を区別して考察する。

<a id="chapter-8-2"></a>
### 8.2　仮説との対応と新規性

H1は正式測定で局所計算削減が観測されなかったため有効性を実証できず、H4もReuse試行0で詳細判定省略を実証できなかった。H2はMicrotype局所レコード容量の差と全体メモリ増加を区別し、総量削減は未達と判定する。H3はDirty Range伝播とFollower局所処理の実装はあるものの、全点参照解との品質比較やEnd-to-Endの節約が確認されていない。H5は全動的への切替は観測されたが、Pの時間悪化を抑える効果は確認できない。ここで「実証できなかった」と「原理的に成立しない」を混同しない。

本研究の新規性として位置付けられるのは、固定コアと動的付加データ、Block単位の判定、Follower・描画への区間伝播、安全側への復帰を一体的な実行時管理として設計した点である。性能改善の有無はその設計上の着想と分離して報告する。外部の先行研究との直接性能比較がないことも含め、検証可能な主張の範囲を限定する。関連機構ごとの詳細な考察は付録Gに残す。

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

第一の限界は、SG-APTが想定する静的再利用や局所更新の利益が、正式Performance記録で成立していないことである。第二に、B0とPの入力イベントは共通化されていても、実際のSolver直前の物理入力の独立した全フレーム照合が未了である。第三に、局所編集から最初の表示更新までの応答時間、Followerの全更新参照解との誤差、各GPU Passの費用の帰属が十分に測定されていない。測定した環境は一台のGPU構成に限られ、結果の一般化にも制約がある。

また、Microtypeの復号、Physics Islands、Rod Repairの専用機構、GPU-Residentの専用タスクなどには、実行記録が0または無効だったものがある。これらを正式Pの増減に直接結び付けることはできない。Fatal Failureが観測されなかったことも、未使用の静的再利用・修復経路の安全性まで証明するものではない。

<a id="chapter-9-2"></a>
### 9.2　優先する再評価

再評価の第一段階では、完全静止、単一Guide編集、Collider接近など局所状態を制御できる入力を用い、Block証明、Static Reuse、Dynamic Payloadの所有、Dirty Range伝播が実際に発生したかをフレーム単位で確認する。第二段階では、全Followerを再構築した参照解と、位置・境界・衝突・時間依存運動の差を比較する。第三段階ではPayload不足、Version不一致、接触などの危険条件でFallback後の品質を確認する。

これらの正当性が成立した後、正式ペアで実適用物理入力をフレームごとに一致させ、分類、Block判定、Payload管理、Guide Solve、Follower再構築、Render Cache更新の各GPU Passを分離計測する。機構別アブレーションでは有効化した機構が実行されたことをCounterで確認し、16.6667 ms予算内割合、p95、全体メモリ、参照品質の改善を再評価する。未実施の再測定結果を本研究の達成事項には含めない。手順と成立条件は付録Hに示す。

<a id="chapter-10"></a>
## 第10章　結論

<a id="chapter-10-1"></a>
### 10.1　研究の成果

本研究では、10万本の表示ストランドを対象とするGuide/Follower型HairSystemに対して、線分単位の状態管理、静的形状の再利用判定、動的付加データの所有管理、Followerおよび描画までの変更区間伝播、全動的処理への復帰を組み合わせるSG-APTを設計・実装した。さらに、処理経路を示すカウンタと性能・安全性指標を使い、方式の実行状況を検証できる基盤を整えた。

<a id="chapter-10-2"></a>
### 10.2　評価から得られた知見

保存された正式90実行では、Pのフレーム時間中央値の18条件平均は10.0587 ms、p95の18条件平均は26.0901 msで、いずれもB0の6.9432 ms、7.3659 msより大きかった。Peak Process Private MemoryもPが10,626.38 MiB、B0が8,171.34 MiBとなり、省時間・省メモリの実証には至らなかった。全動的経路100%、Static Reuse試行0という結果から、設計した局所省略の利益は今回の条件では評価できない。一方で、観測した数値異常0件と、Quality Outcome Issue 139件の存在は別々の事実である。

本研究は、SG-APTの統合的な更新管理の設計と実装、および正式測定で生じた負の結果と実行経路の対応を示した。局所更新が成立すれば速くなると一般化したものではなく、同一物理入力の再照合、局所処理時のFollower品質、Block再利用の実行、管理費用を含む総時間の分析が実証の前提であることを明らかにした。従ってSG-APTは、現時点で高速化を実証済みの方式ではなく、必要な性能・安全性の成立条件と未解決課題を可視化した提案方式として結論づける。

<a id="references"></a>
## 参考文献

\[1\] M. Müller et al., “Position Based Dynamics,” Journal of Visual Communication and Image Representation, 2007.

\[2\] M. Macklin et al., “XPBD: Position-Based Simulation of Compliant Constrained Dynamics,” Motion in Games, 2016.

\[3\] M. Bergou et al., “Discrete Elastic Rods,” ACM Transactions on Graphics, 2008.

\[4\] “Stable Cosserat Rods,” SIGGRAPH, 2025.

\[5\] H. Nguyen et al., “Hair Animation and Rendering in the Nalu Demo,” GPU Gems 2, 2005.

\[6\] AMD GPUOpen, “TressFX,” GPUOpen技術資料.

\[7\] Epic Games, “Hair Rendering and Simulation in Unreal Engine,” Unreal Engine技術資料.

\[8\] “Interactive Hair Simulation on the GPU using ADMM,” 2023.

\[9\] “Augmented Mass-Spring Model for Real-Time Dense Hair Simulation,” arXiv preprint (2024), ICCV (2025).

\[10\] M. Li et al., “Incremental Potential Contact: Intersection- and Inversion-free, Large-Deformation Dynamics,” ACM Transactions on Graphics, 2020.

\[11\] M. Li et al., “Codimensional Incremental Potential Contact,” ACM Transactions on Graphics, 2021.

\[12\] “Neural Strands: Learning Hair Geometry and Appearance from Multi-View Images,” ECCV, 2022.

\[13\] Z. Wang et al., “NeuWigs: A Neural Dynamic Model for Volumetric Hair Capture and Animation,” CVPR, 2023.

\[14\] “Quaffure: Real-Time Quasi-Static Neural Hair Simulation,” 2024.

\[15\] “Neuralocks: Real-Time Dynamic Neural Hair Simulation,” 2025.

\[16\] “HairFormer: Transformer-Based Dynamic Neural Hair Simulation,” 2025.

\[17\] “AGIPC: Adaptive In-Solve Algebraic Coarsening for GPU IPC,” SIGGRAPH, 2026.

\[18\] D. Guo et al., “Heterogeneous Subspace Corrections for GPU Deformable Multibody Dynamics,” ACM Transactions on Graphics, 2026.

\[19\] J. E. Zhang et al., “Progressing Level-of-Detail Animation for Volumetric Elastodynamics,” ACM Transactions on Graphics, 2026.

\[20\] A. Shi et al., “Curvature Space Editing of Highly-Coiled Hair,” SIGGRAPH, 2026.

\[21\] “HairGPT: A Unified Autoregressive Framework for 3D Realistic Hairstyle Synthesis,” SIGGRAPH, 2026.

\[22\] Y. Shen et al., “HairLRM: Strand-based Hair Modeling via Large Reconstruction Models,” SIGGRAPH, 2026.

---

[技術補足資料（Appendix A～H）を見る](appendix/README.md)
