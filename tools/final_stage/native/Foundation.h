#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace experiment {
namespace fs = std::filesystem;
struct Json {
    enum class Kind { Null, Bool, Number, String, Array, Object };
    Kind kind = Kind::Null;
    std::string scalar;
    std::vector<Json> array;
    std::map<std::string, Json> object;
    static Json boolean(bool v);
    static Json number(std::uint64_t v);
    static Json string(std::string v);
    static Json list(std::vector<Json> v);
    static Json record(std::map<std::string, Json> v);
};
Json parseJson(std::string_view s);
std::string dumpJson(const Json& v);
std::vector<Json> parseJsonLines(std::string_view s);
std::vector<std::vector<std::string>> parseCsv(std::string_view s);
std::string dumpCsv(const std::vector<std::vector<std::string>>& rows);
struct Statistics {
    std::size_t count = 0;
    double mean = 0, median = 0, p95 = 0, p99 = 0, minimum = 0, maximum = 0, overBudgetRate = 0;
};
Statistics summarize(std::vector<double> values, double budget);
std::string readFile(const fs::path& path);
void writeNewFile(const fs::path& path, std::string_view bytes);
void writeNewJson(const fs::path& path, const Json& value);
std::string sha256File(const fs::path& path);
std::string sha256Bytes(std::string_view bytes);
std::string utf8(std::wstring_view s);
std::wstring wide(std::string_view s);
std::string utcNow();
std::wstring quoteWindowsArgument(std::wstring_view value);
struct ProcessSpec {
    fs::path executable, workingDirectory, evidenceDirectory;
    std::vector<std::wstring> arguments;
    std::uint32_t timeoutMs = 0;
    std::map<std::wstring,std::wstring> environment;
    bool isolateHairGpuEnvironment = false;
    bool guardWindow = false;
    bool sampleProcess = false;
    std::string formalWindowRevision;
    fs::path formalWindowEvidence;
    std::uint32_t sampleIntervalMs = 3000;
};
struct ProcessResult {
    std::uint32_t exitCode = 0;
    bool timedOut = false;
    std::uint32_t nativeExitCode = 0;
    bool guardPassed = false;
};
ProcessResult runProcess(const ProcessSpec& spec);
void createDevelopmentSession(const fs::path& outputRoot, const std::wstring& id,
                              const fs::path& repo, const fs::path& git, const std::string& expectedCommit);
void selfTest(const fs::path& ownExe);
struct PrepareSpec {
    fs::path outputRoot, repo, git, msbuild, nvidia, powershell;
    std::wstring id, signingThumbprint;
    std::string expectedCommit;
};
void prepareDevelopment(const PrepareSpec& spec);
void verifyDevelopmentHost(const fs::path& repo,const fs::path& session,const fs::path& nvidia,const std::string& phase);
Json checkDevelopmentReady(const fs::path& repo,const fs::path& session);
Json qualificationPlan();
void preparationSelfTest();
void freezeFormalAsset(const fs::path& model,const fs::path& destination,const fs::path& viewer,const fs::path& repo,const fs::path& git,const std::string& operatorName,bool refreeze,const std::vector<fs::path>& manual);
void verifyFormalAsset(const fs::path& bundle,const fs::path& viewer={});
void formalAssetSelfTest();
Json nativePreflight(const fs::path& repo,bool requireFxc,bool requireClean,const fs::path& telemetry={});
void preflightSelfTest();
Json hypothesisGate(const Json& input);
void hypothesisSelfTest();
int practicalReport(const fs::path& input,const fs::path& output,unsigned window);
void practicalReportSelfTest();
int legacyNoveltyReport(const Json& config);
int legacyNoveltyGate(const fs::path& evidence,const fs::path& output,bool allowMissingGtx);
void legacyNoveltySelfTest();
int legacyMatrixOrchestrator(const Json& config,bool practical);
void legacyOrchestratorSelfTest();
int nativeReadiness(const fs::path& repo,const fs::path& viewer,const fs::path& git,const fs::path& output,const std::string& method,unsigned warmup,unsigned timeoutSeconds);
void readinessSelfTest();
int step0Validate(const fs::path& run,unsigned minimum,const std::string& label);
int step0Aggregate(const fs::path& list,const fs::path& output);
void step0SelfTest();
Json diagnosticPlan(const std::string& phase,const std::string& arm);
Json exploratoryPlan(const std::string& phase);
int diagnosticRun(const Json& config,bool exploratory);
void diagnosticSelfTest();
std::map<std::wstring,std::wstring> checkedAssetBinding(const Json& manifest,const fs::path& asset,const fs::path& topology,const fs::path& settings);
void assetBindingSelfTest();
int localDebugReport(const fs::path& repo,const fs::path& run,const std::string& name,int exitCode,bool recover,bool commit,bool push,unsigned watchPid=0,unsigned watchSeconds=0);
void localDebugSelfTest(const fs::path& ownExe);
void localDebugSourceContracts(const fs::path& repo);
int proxyPipeline(const Json& config,bool research);
void proxyResearchSelfTest();
void proxyDatabaseSelfTest(const fs::path& repo,const fs::path& output);
void phaseWorkbookExport(const fs::path& db,const fs::path& output);
void finalWorkbookExport(const fs::path& db,const fs::path& output);
Json formalOutcomePolicy(const Json& validation,const std::string& revision);
void formalOutcomeSelfTest();
int completionGate(const fs::path& config,const fs::path& output,const std::string& mode);
void completionGateSelfTest();
Json legacyGateAliases(const Json& request);
Json legacyGateReplay(const Json& config,const fs::path& output);
void legacyGateSelfTest();
int preNoveltyAggregate(const fs::path& root,const fs::path& config,const fs::path& repo,const fs::path& git,const fs::path& tar,unsigned seed,bool v2);
void preNoveltySelfTest();
int finalEvidenceReport(const fs::path& root,const fs::path& output);
void finalEvidenceSelfTest();
void preNoveltySourceContracts(const fs::path& repo);
void finalDatabaseSelfTest(const fs::path& schema,const fs::path& output);
void noveltySourceContracts(const fs::path& repo);
void ownerSourceArchive(const fs::path& repo,const fs::path& git,const fs::path& output);
Json materializeBranchContext(const fs::path& repo,const fs::path& git,const fs::path& config,const fs::path& output,const fs::path& envFile,bool allowDetached);
void branchContextSelfTest(const fs::path& git);
Json experimentRunPlan(const fs::path& repo, bool qualification, unsigned thermalCycles = 3);
void matrixSelfTest();
Json legacyMatrixOrder(const Json& request);
Json legacySuiteCasePlan(const Json& request);
void legacySuitePlanSelfTest();
Json seededEvents(const std::string& scenario,unsigned seed,unsigned warmup,unsigned measurement,unsigned duration);
Json seededTimeline(const fs::path& repo,const std::string& scenario,unsigned seed,unsigned warmup,unsigned measurement);
void materializeDevelopmentInputs(const fs::path& repo,const fs::path& output,bool qualification,unsigned cycles);
void seededInputSelfTest();
Json methodSettings(const std::string& method);
std::string shaderTreeSha256(const fs::path& repo);
Json auditDevelopmentTelemetry(const fs::path& frames,const fs::path& jsonl,const Json& config);
void runDevelopmentCase(const fs::path& repo,const fs::path& session,const fs::path& git,
                        bool qualification,unsigned cycles,const std::string& runKey);
void runtimeSelfTest();
int runNativeFormalMatrix(const fs::path& repo,const fs::path& session,const fs::path& git,const fs::path& nvidia,const fs::path& output,const std::string& profile,const std::string& scenarios,const std::string& seeds,unsigned repetitions,const std::string& revision);
Json nativeFormalHostSnapshot(const fs::path& repo,const fs::path& nvidia,const fs::path& evidence);
Json nativeFormalMatrixPlan(const fs::path& repo,const std::string& profile,const std::string& scenarios,const std::string& seeds,unsigned repetitions,const std::string& revision);
void nativeFormalMatrixSelfTest(const fs::path& repo);
void verifyNativeFormalCase(const fs::path& directory,const Json& row,const Json& session,bool counted=true);
Json verifyNativeQualification(const fs::path& repo,const fs::path& session,const fs::path& root);
Json analyzeVisualBmp(const fs::path& path,unsigned maximumAxisSamples=256);
Json auditVisualBmp(const fs::path& path,const Json& config);
void visualSelfTest();
Json auditDecisionLog(const fs::path& path,std::uint64_t start,std::uint64_t stop,bool bounded);
void validateObservedSettings(const Json& config,const Json& settings,const Json& summary,const std::map<std::wstring,std::wstring>& environment);
Json evidenceIndex(const fs::path& directory);
void verifyEvidenceIndex(const fs::path& directory,const Json& index);
void captureDevelopmentMatrix(const fs::path& repo,const fs::path& session,const fs::path& git);
void reportDevelopmentMatrix(const fs::path& repo,const fs::path& session,const fs::path& output);
void archiveDevelopmentSession(const fs::path& session,const fs::path& output,const fs::path& tar);
void reportingSelfTest();
int formalStatisticalReport(const fs::path& session,const std::string& revision);
int formalFinalGate(const fs::path& session,const std::string& revision);
Json formalGuardAudit(const fs::path& session,const std::string& revision);
void formalEvidenceSelfTest();
Json auditProcessSamples(const fs::path& path,const Json& config);
void hardwareSelfTest();
Json verifyViewerSignature(const fs::path& viewer,const std::string& thumbprint);
void validateBaselineEvidence(const fs::path& directory,const Json& settings,const Json& summary);
Json validateProposalTelemetry(const fs::path& path);
void validateDevelopmentQualification(const fs::path& repo,const fs::path& session);
Json resourceEstimate(const fs::path& repo);
Json namingAudit(const fs::path& repo);
void sourceContractTests(const fs::path& repo);
void extendedSourceContracts(const fs::path& repo);
Json extendedAnalysis(const std::string& operation,const Json& input);
Json exploratoryOperation(const std::string& operation,const Json& input);
void extendedAnalysisSelfTest();
Json generateLegacyMatrix(bool final5,const Json& input);
void writeLegacyMatrix(bool final5,const Json& input);
void coreEvaluation(const Json& input);
void legacyUtilitiesSelfTest();
void migratedPhysicsTests(const fs::path& repo);
void shaderSafetyContracts(const fs::path& repo);
void exploratorySelfTest();
Json compareTrajectories(const fs::path& left,const fs::path& reference,std::uint64_t first,std::uint64_t stop,double dt);
Json auditStaticClassification(const fs::path& left,const fs::path& reference,const fs::path& flags,std::uint64_t first,std::uint64_t stop,double threshold);
void trajectorySelfTest();
void bundleLock(const fs::path& bundle,const fs::path& config,const fs::path& repo,const fs::path& git,bool refreeze);
void bundleLockSelfTest();
int startupTest(const fs::path& viewer,const fs::path& report,unsigned repetitions,unsigned startupMs,unsigned runMs,unsigned shutdownMs);
void captureDevelopmentQualification(const fs::path& repo,const fs::path& session,const fs::path& git,const fs::path& nvidia);
struct WindowGuard {
    explicit WindowGuard(std::uint32_t pid, bool shutdownGrace=true);
    // observe() is called while the process is alive; finish() only after exit.
    void observe();
    void finish();
    bool passed() const;
    Json evidence(std::uint32_t nativeExitCode) const;
    Json formalEvidence(std::uint32_t nativeExitCode,const std::string& revision) const;
private:
    std::uint32_t pid_;
    std::uintptr_t hwnd_ = 0;
    std::uint64_t started_, lostAt_ = 0, graceMs_ = 2000;
    std::string startedUtc_;
    Json initialClient_, lockedClient_, primaryAtLock_, styleBefore_, styleAfter_;
    bool locked_ = false, lost_ = false, finished_ = false;
    std::string failure_;
    std::vector<Json> violations_;
    void fail(const std::string& kind, Json observed = {});
};
std::uint32_t guardedExitCode(std::uint32_t nativeExitCode, bool passed);
int monitorFormalWindow(std::uint32_t pid,const fs::path& expectedExe,const fs::path& evidence,const std::string& revision);
void formalWindowGuardSelfTest();
}
