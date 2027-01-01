
#include "MqttMapping.h"

#include <iostream>
#include <string>
#include <variant>
#include <vector>

namespace
{
    int testsPassed = 0;
    int testsFailed = 0;

    void check(bool condition, const std::string& testName)
    {
        if (condition)
        {
            ++testsPassed;
            std::cout << "[PASS] " << testName << '\n';
        }
        else
        {
            ++testsFailed;
            std::cerr << "[FAIL] " << testName << '\n';
        }
    }

    MqttMetricRule createRule(
        const std::string& arrayPath,
        const std::string& matchKey,
        const std::string& matchValue,
        const std::string& field,
        const std::string& metricName,
        MetricDataType dataType,
        const std::string& unit)
    {
        MqttMetricRule rule;

        rule.arrayPath = nlohmann::json::json_pointer(arrayPath);

        if (!matchKey.empty())
        {
            rule.match[matchKey] = matchValue;
        }

        rule.field = nlohmann::json::json_pointer(field);
        rule.metricName = metricName;
        rule.dataType = dataType;
        rule.unit = unit;

        return rule;
    }

    const Metric* findMetric(const std::vector<Metric>& metrics, const std::string& name)
    {
        for (const auto& metric : metrics)
        {
            if (metric.name == name)
            {
                return &metric;
            }
        }

        return nullptr;
    }

    void testDht11Mapping()
    {
        nlohmann::json payload = {
            {"readings", nlohmann::json::array({
                {
                    {"type", "DHT11"},
                    {"temperature", 24.5},
                    {"humidity", 61.0}
                }
            })}
        };

        std::vector<MqttMetricRule> rules = {
            createRule("/readings", "type", "DHT11", "/temperature", "temperature", MetricDataType::Double, "C"),

            createRule("/readings", "type", "DHT11", "/humidity", "humidity", MetricDataType::Double, "%")
        };

        const auto metrics = applyMapping(payload, rules, 12345);

        const auto* temperature = findMetric(metrics, "temperature");
        const auto* humidity = findMetric(metrics, "humidity");

        check(temperature != nullptr, "DHT11 temperature metric is created");
        check(humidity != nullptr, "DHT11 humidity metric is created");

        if (temperature)
        {
            check(std::get<double>(temperature->value) == 24.5,"DHT11 temperature value is correct");

            check(temperature->unit == "C", "DHT11 temperature unit is correct");
        }

        if (humidity)
        {
            check(std::get<double>(humidity->value) == 61.0, "DHT11 humidity value is correct");

            check(humidity->unit == "%", "DHT11 humidity unit is correct");
        }
    }

    void testOtherSensorMapping()
    {
        nlohmann::json payload = {
            {"readings", nlohmann::json::array({
                {
                    {"type", "SHOCK"},
                    {"detected", true}
                },
                {
                    {"type", "LIGHT"},
                    {"intensity", 750}
                },
                {
                    {"type", "BUTTON"},
                    {"pressed", false}
                }
            })}
        };

        std::vector<MqttMetricRule> rules = {
            createRule("/readings", "type", "SHOCK", "/detected", "shockDetected", MetricDataType::Boolean, ""),

            createRule("/readings", "type", "LIGHT", "/intensity", "lightIntensity", MetricDataType::Integer, ""),

            createRule("/readings", "type", "BUTTON", "/pressed", "buttonPressed", MetricDataType::Boolean, "")
        };

        const auto metrics = applyMapping(payload, rules, 12345);

        const auto* shock = findMetric(metrics, "shockDetected");
        const auto* light = findMetric(metrics, "lightIntensity");
        const auto* button = findMetric(metrics, "buttonPressed");

        check(shock != nullptr, "SHOCK metric is created");
        check(light != nullptr, "LIGHT metric is created");
        check(button != nullptr, "BUTTON metric is created");

        if (shock)
            check(std::get<bool>(shock->value) == true, "SHOCK value is correct");

        if (light)
            check(std::get<int>(light->value) == 750, "LIGHT value is correct");

        if (button)
            check(std::get<bool>(button->value) == false, "BUTTON value is correct");
    }

    void testRootLevelMapping()
    {
        nlohmann::json payload = {
            {"timestamp", 987654}
        };

        std::vector<MqttMetricRule> rules = {
            createRule("", "", "", "/timestamp", "uptimeMs", MetricDataType::Integer, "ms")
        };

        const auto metrics = applyMapping(payload, rules, 12345);

        const auto* uptime = findMetric(metrics, "uptimeMs");

        check(uptime != nullptr, "Root-level uptime metric is created");

        if (uptime)
        {
            check(std::get<int>(uptime->value) == 987654, "Uptime value is correct");

            check(uptime->unit == "ms", "Uptime unit is correct");
        }
    }

    void testNonArrayReadings()
    {
        nlohmann::json payload = {
            {"readings", "not-an-array"},
            {"timestamp", 987654}
        };

        std::vector<MqttMetricRule> rules = {
            createRule(
                "/readings",
                "type",
                "DHT11",
                "/temperature",
                "temperature",
                MetricDataType::Double,
                "C"
            ),

            createRule(
                "",
                "",
                "",
                "/timestamp",
                "uptimeMs",
                MetricDataType::Integer,
                "ms"
            )
        };

        const auto metrics = applyMapping(payload, rules, 12345);

        check(metrics.size() == 1, "Non-array readings are skipped while root-level mapping continues");

        check(findMetric(metrics, "temperature") == nullptr, "Temperature metric is not created for non-array readings");

        const auto* uptime = findMetric(metrics, "uptimeMs");

        check(uptime != nullptr,"Root-level uptime metric is still created");

        if (uptime){
            check(std::get<int>(uptime->value) == 987654,"Root-level uptime value is correct");
        }
    }

    void testUnknownSensor()
    {
        nlohmann::json payload = {
            {"readings", nlohmann::json::array({
                {
                    {"type", "UNKNOWN"},
                    {"value", 42}
                }
            })}
        };

        std::vector<MqttMetricRule> rules = {
            createRule("/readings", "type", "DHT11", "/temperature", "temperature", MetricDataType::Double, "C")
        };

        const auto metrics = applyMapping(payload, rules, 12345);

        check(metrics.empty(), "Unknown sensor type produces no metric");
    }

    void testMissingMappedField()
    {
        nlohmann::json payload = {
            {"readings", nlohmann::json::array({{
                {"type", "DHT11"},
                {"temperature", 24.5}
                // humidity is intentionally missing

            }})}};

        std::vector<MqttMetricRule> rules = {
            createRule("/readings", "type", "DHT11", "/temperature", "temperature", MetricDataType::Double, "C"),

            createRule("/readings", "type", "DHT11", "/humidity", "humidity", MetricDataType::Double, "%")
        };

        const auto metrics = applyMapping(payload, rules, 12345);

        const auto* temperature = findMetric(metrics, "temperature");
        const auto* humidity = findMetric(metrics, "humidity");

        check(metrics.size() == 1, "Missing mapped field does not create a default-valued metric");

        check(temperature != nullptr,
              "Available temperature metric is still created");

        check(humidity == nullptr,"Missing humidity metric is omitted");

        if (temperature)
        {
            check(std::get<double>(temperature->value) == 24.5,
                  "Temperature value remains correct");
        }
    }
}

int main()
{
    testDht11Mapping();
    testOtherSensorMapping();
    testRootLevelMapping();
    testNonArrayReadings();
    testUnknownSensor();
    testMissingMappedField();

    std::cout << "\nTest results: "<< testsPassed << " passed, " << testsFailed << " failed.\n";

    return testsFailed == 0 ? 0 : 1;
}
