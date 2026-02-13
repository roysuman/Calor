#include <iostream>
#include <vector>
#include <string>
#include <chrono>
#include <thread>
#include <atomic>
#include <cassert>
#include <cmath>
#include <map>
#include <algorithm>
#include <filesystem>

#include "external/httplib.h"
#include "calor/DataPointPayload.hpp"
#include "calor/Config.hpp"
#include "calor/Logger.hpp"

namespace fs = std::filesystem;

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <sys/types.h>
#include <signal.h>
#endif

// Helper to remove data directory and WAL file
void clean_data_and_wal(const std::string& data_path, const std::string& wal_file_path) {
    fs::remove_all(data_path);
    fs::remove(wal_file_path);
}

// Helper to start the server in a separate process
// Returns PID of the server process
pid_t start_server(const std::string& server_executable_path, const std::string& config_file_path) {
#ifdef _WIN32
    STARTUPINFO si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    std::string cmd = server_executable_path + " " + config_file_path;
    if (!CreateProcess(NULL,
                       const_cast<char*>(cmd.c_str()),
                       NULL,
                       NULL,
                       FALSE,
                       CREATE_NO_WINDOW,
                       NULL,
                       NULL,
                       &si,
                       &pi)
    ) {
        std::cerr << "CreateProcess failed (" << GetLastError() << ").\n";
        return -1;
    }
    CloseHandle(pi.hThread);
    return pi.dwProcessId;
#else
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork failed");
        return -1;
    } else if (pid == 0) {
        // Child process: Not redirecting stdout/stderr to allow debugging server output
        // freopen("/dev/null", "w", stdout);
        // freopen("/dev/null", "w", stderr);

        // Use absolute paths for execl
        std::string absolute_server_path = fs::absolute(server_executable_path).string();
        std::string absolute_config_path = fs::absolute(config_file_path).string();

        execl(absolute_server_path.c_str(), absolute_server_path.c_str(), absolute_config_path.c_str(), (char*)NULL);
        perror("execl failed"); // Should not reach here
        _exit(1);
    }
    // Parent process
    return pid;
#endif
}

// Helper to stop the server process
void stop_server(pid_t pid) {
    if (pid == -1) return;
#ifdef _WIN32
    TerminateProcess(OpenProcess(PROCESS_TERMINATE, FALSE, pid), 0);
    CloseHandle(OpenProcess(PROCESS_TERMINATE, FALSE, pid));
#else
    kill(pid, SIGTERM);
#endif
}

int main() {
    const std::string server_executable = "./build/calor_server";
    const std::string config_file = "./config.yaml";
    const std::string base_url = "http://localhost:8080";
    const std::string data_dir = "data";
    const std::string wal_file = "calor_wal_node1.log";

    httplib::Client client(base_url);

    pid_t server_pid = -1;
    int test_status = 0;

    try {
        // 1. Cleanup old data and WAL files
        std::cout << "Cleaning up old data and WAL files...\n";
        clean_data_and_wal(data_dir, wal_file);

        // 2. Start the Calor server
        std::cout << "Starting Calor server...\n";
        server_pid = start_server(server_executable, config_file);
        if (server_pid == -1) {
            std::cerr << "Failed to start server. Exiting.\n";
            return 1;
        }

        // Wait for server to become ready, with polling
        std::cout << "Waiting for server to become ready...\n";
        bool server_ready = false;
        for (int i = 0; i < 20; ++i) { // Try for up to 20 seconds
            if (client.Get("/health") && client.Get("/health")->status == 200) {
                server_ready = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }

        if (!server_ready) {
            std::cerr << "Server did not become ready in time. Exiting.\n";
            test_status = 1;
            goto cleanup;
        }
        std::cout << "Server is ready.\n";

        // 3. Prepare test data
        std::cout << "Preparing test data...\n";
        std::map<std::string, std::vector<std::pair<uint64_t, double>>> test_data;
        test_data["cpu.usage"] = {{1700000000, 0.5}, {1700000001, 0.6}, {1700000002, 0.7}};
        test_data["mem.free"] = {{1700000000, 1024.0}, {1700000001, 1023.5}};

        // 4. Send writes
        std::cout << "Sending write requests...\n";
        for (const auto& metric_entry : test_data) {
            const std::string& metric_name = metric_entry.first;
            for (const auto& dp : metric_entry.second) {
                uint64_t timestamp = dp.first;
                double value = dp.second;

                std::string body = metric_name + "," + std::to_string(timestamp) + "," + std::to_string(value);
                auto res = client.Post("/write", body, "text/plain");

                if (!res || res->status != 200) {
                    std::cerr << "Write failed for " << metric_name << ": " << (res ? std::to_string(res->status) : "Connection Error") << "\n";
                    test_status = 1;
                    goto cleanup;
                }
            }
        }
        std::cout << "Write requests sent successfully.\n";
        std::this_thread::sleep_for(std::chrono::seconds(1)); // Give server time to process async writes

        // 5. Query and validate data
        std::cout << "Querying and validating data...\n";
        for (const auto& metric_entry : test_data) {
            const std::string& metric_name = metric_entry.first;
            std::vector<std::pair<uint64_t, double>> expected_points_copy = metric_entry.second;

            std::string query_path = "/query?metric=" + httplib::encode_uri(metric_name);
            auto res = client.Get(query_path);

            if (!res || res->status != 200) {
                std::cerr << "Query failed for " << metric_name << ": " << (res ? std::to_string(res->status) : "Connection Error") << "\n";
                test_status = 1;
                goto cleanup;
            }

            // Manually parse JSON to extract timestamps and values.
            // Expecting format: [{"timestamp":TS,"value":VAL}, ...]
            std::string json_body = res->body;
            std::vector<std::pair<uint64_t, double>> received_points;

            size_t pos = 0;
            while ((pos = json_body.find("{\"timestamp\":", pos)) != std::string::npos) {
                size_t ts_start = pos + std::string("{\"timestamp\":").length();
                size_t ts_end = json_body.find(",", ts_start);
                uint64_t ts = std::stoull(json_body.substr(ts_start, ts_end - ts_start));

                size_t val_start = json_body.find("\"value\":", ts_end) + std::string("\"value\":").length();
                size_t val_end = json_body.find("}", val_start);
                double val = std::stod(json_body.substr(val_start, val_end - val_start));

                received_points.push_back({ts, val});
                pos = val_end;
            }

            // Sort both vectors to ensure consistent comparison
            std::sort(received_points.begin(), received_points.end());
            std::sort(expected_points_copy.begin(), expected_points_copy.end());

            // Validate received points
            if (received_points.size() != expected_points_copy.size()) {
                std::cerr << "Validation failed for " << metric_name << ": Expected " << expected_points_copy.size() << " points, got " << received_points.size() << "\n";
                test_status = 1;
                goto cleanup;
            }

            for (size_t i = 0; i < received_points.size(); ++i) {
                if (received_points[i].first != expected_points_copy[i].first ||
                    std::abs(received_points[i].second - expected_points_copy[i].second) > 1e-9) { // Floating point comparison
                    std::cerr << "Validation failed for " << metric_name << " at index " << i << ": Expected (" << expected_points_copy[i].first << ", " << expected_points_copy[i].second << "), Got (" << received_points[i].first << ", " << received_points[i].second << ")\n";
                    test_status = 1;
                    goto cleanup;
                }
            }
            std::cout << "Validation successful for metric: " << metric_name << "\n";
        }

    } catch (const std::exception& e) {
        std::cerr << "Integration Test Error: " << e.what() << "\n";
        test_status = 1;
    }

cleanup:
    // 6. Stop the server and clean up data
    std::cout << "Stopping server and cleaning up...\n";
    stop_server(server_pid);
    clean_data_and_wal(data_dir, wal_file);

    if (test_status == 0) {
        std::cout << "ALL INTEGRATION TESTS PASSED!\n";
    } else {
        std::cerr << "INTEGRATION TESTS FAILED!\n";
    }

    return test_status;
}
