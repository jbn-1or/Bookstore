#include "Log.hpp"
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>

// 构造函数：初始化日志的所有字段
Log::Log(const std::string& t, const std::string& op_id, const std::string& op, const std::string& det)
    : time(t), operator_id(op_id), operation(op), details(det) {}

/**
 * 转换为存储格式字符串
 * 格式：Time\tOperator\tOperation\tDetails\n
 * 时间戳格式为YYYY-MM-DD HH:MM:SS，其他字段按原始值存储
 */
std::string Log::to_string() const {
    std::stringstream ss;
    ss << time << "\t"
       << operator_id << "\t"
       << operation << "\t"
       << details << "\n";
    return ss.str();
}

namespace {
const char* const audit_path = "Audit.data";
}

AuditLog::AuditLog() : output(audit_path, std::ios::app) {}

void AuditLog::record(int privilege, const std::string& actor,
                      const std::string& operation, const std::string& details) {
    const auto now = std::time(nullptr);
    std::ostringstream time;
    if (const auto* local = std::localtime(&now)) {
        time << std::put_time(local, "%Y-%m-%d %H:%M:%S");
    }
    output << privilege << '\t' << Log(time.str(), actor, operation, details).to_string();
    output.flush();
}

void AuditLog::report(bool employees_only) {
    std::cout << "Time\tOperator\tOperation\tDetails\n";
    std::ifstream input(audit_path);
    std::string line;
    while (std::getline(input, line)) {
        if (line.size() < 2 || line[1] != '\t') continue;
        if (!employees_only || line[0] == '3') std::cout << line.substr(2) << '\n';
    }
}
