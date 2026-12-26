// report.html: one file without outside references, so it can be sent to somebody as it is.
#pragma once
#include "harness/harness.h"

struct HtmlSink : ReportSink { const char* file() const override { return "report.html"; } void write(std::FILE*, const RunResult&) const override; };
// For runs that have a text summary but no single tests: --stability and --bench. verdict: 0 good, 1 bad, 2 not finished.
void writeHtmlText(std::FILE*, const std::string& title, const std::string& device, const std::string& api, int verdict, const std::string& result, const std::string& text);
