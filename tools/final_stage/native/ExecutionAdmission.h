#pragma once
#include "Foundation.h"

namespace experiment {
// Classification is independent of localized Windows message text.
enum class AdmissionFailure { None, PolicyBlocked, StartFailed, Timeout, NonzeroExit, ProcessError };
AdmissionFailure classifyAdmission(bool started, std::uint32_t nativeError, bool timedOut, std::uint32_t exitCode, bool processError=false);
const char* admissionFailureName(AdmissionFailure failure);
bool validSigningThumbprint(std::string_view thumbprint);
bool signingIdentityMatches(std::string_view expected, std::string_view actual);
bool certificateEligible(bool present, bool privateKey, bool timeValid, bool codeSigningEku);
bool admissionAccepted(bool signatureValid, bool signerMatches, bool hashMatches, AdmissionFailure failure);
bool relevantIntegrityEvent(unsigned id, std::wstring_view message, std::wstring_view executableName);
Json executionIntegrityEvents(const fs::path& executable);
bool approvedHashMatches(std::string_view expected, std::string_view actual);
Json verifyExecutionAdmissionSignature(const fs::path& executable, const std::string& thumbprint, const std::string& expectedSha256 = {});
}
