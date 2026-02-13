// MIT License

// Copyright (c) 2023

// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:

// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.

// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>

#include "calor/Logger.hpp"
#include "calor/ShardMap.hpp"

using namespace calor;

/**
 * Calor Performance Suite
 * Compares GORILLA_CLASSIC vs CHIMP_ADVANCED on the same data set.
 */
class CalorBenchmark {
public:
    CalorBenchmark(size_t points) : numPoints(points) {}

    /**
     * Executes the ingestion test against a specific ShardMap
     * configuration.
     */
    void runTest(ShardMap& shardMap, const std::string& label) {
        std::string metricName = "log:metric.benchmark";
        uint64_t timestamp = 1700999987;

        std::vector<double> data = generateNoisySineWave(numPoints);

        auto start = std::chrono::high_resolution_clock::now();

        for (double val : data) {
            shardMap.write(metricName, timestamp, val);
            timestamp += 1;
        }

        auto end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double> diff = end - start;

        double throughput = (numPoints / diff.count()) / 1'000'000.0;

        printResults(label, throughput, diff.count());
    }

    void runQueryTest(ShardMap& shardMap, const std::string& label) {
        std::string metricName = "log:metric.benchmark";
        uint64_t startTime = 1700999987;
        uint64_t endTime = startTime + numPoints;

        auto start = std::chrono::high_resolution_clock::now();

        std::vector<DataPoint> results;
        shardMap.query(metricName, startTime, endTime, results);

        auto end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double> diff = end - start;

        double throughput = (results.size() / diff.count()) / 1'000'000.0;

        printQueryResults(label, throughput, diff.count(), results.size());
    }

private:
    size_t numPoints;

    /**
     * Generates data with controlled entropy (rounded to 3 decimal
     * places).
     */
    std::vector<double> generateNoisySineWave(size_t n) {
        std::vector<double> vals;
        vals.reserve(n);
        std::default_random_engine generator(42);
        std::uniform_real_distribution<double> noise(-0.05, 0.05);

        for (size_t i = 0; i < n; ++i) {
            double raw = 50.0 + (10.0 * std::sin(i * 0.01)) + noise(generator);
            vals.push_back(std::round(raw * 1000.0) / 1000.0);
        }
        return vals;
    }

    void printResults(const std::string& algo, double mpps, double time) {
        std::cout << "  [" << std::left << std::setw(16) << algo
                  << " - Ingestion]" << std::endl;
        std::cout << "    Throughput   : " << std::fixed << std::setprecision(2)
                  << mpps << " M pts/sec" << std::endl;
        std::cout << "    Total Time   : " << time << " s" << std::endl;
    }

    void printQueryResults(const std::string& algo, double mpps, double time,
                           size_t numPoints) {
        std::cout << "  [" << std::left << std::setw(16) << algo << " - Query]"
                  << std::endl;
        std::cout << "    Throughput   : " << std::fixed << std::setprecision(2)
                  << mpps << " M pts/sec" << std::endl;
        std::cout << "    Total Time   : " << time << " s" << std::endl;
        std::cout << "    Points       : " << numPoints << std::endl;
        std::cout << "------------------------------------------" << std::endl;
    }
};

int main() {
    try {
        size_t totalPoints = 1'000'000;
        size_t numShards = 8;
        CalorBenchmark bench(totalPoints);

        std::cout << "==========================================" << std::endl;
        std::cout << "    CALOR UNIFIED COMPRESSION BENCHMARK   " << std::endl;
        std::cout << "==========================================" << std::endl;

        ShardMap gorillaMap(numShards, EncodingType::GORILLA_CLASSIC);
        bench.runTest(gorillaMap, "GORILLA_CLASSIC");
        bench.runQueryTest(gorillaMap, "GORILLA_CLASSIC");

        ShardMap chimpMap(numShards, EncodingType::CHIMP_ADVANCED);
        bench.runTest(chimpMap, "CHIMP_ADVANCED");
        bench.runQueryTest(chimpMap, "CHIMP_ADVANCED");

        spdlog::shutdown();

    } catch (const std::exception& e) {
        std::cerr << "Benchmark Error: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
