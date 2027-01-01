#include "OpcUaConnector.h"
#include <algorithm>
#include "TimeUtils.h"
#include <fstream>
#include <chrono>
#include <thread>
#include <iostream>


namespace
{

    /**
     * @brief Loads a binary file into an OPC UA ByteString.
     *
     * Used to load the client certificate and private key from disk.
     *
     * @param path Path to the binary file.
     * @return File contents as an OPC UA ByteString.
     *
     * @throws std::runtime_error If the file cannot be opened.
     */
    opcua::ByteString loadBinaryFile(const std::string& path)
    {
        std::ifstream file(path, std::ios::binary);

        if(!file){
            throw std::runtime_error("Could not open file: " + path);
        }

        std::vector<uint8_t> buffer ((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

        return opcua::ByteString(buffer.begin(), buffer.end());
    }

    opcua::MessageSecurityMode parseSecurityMode(const std::string& mode){

        if(mode == "None"){
            return opcua::MessageSecurityMode::None;
        }
        if(mode == "Sign"){
            return opcua::MessageSecurityMode::Sign;
        }
        if(mode == "SignAndEncrypt"){
            return opcua::MessageSecurityMode::SignAndEncrypt;
        }

        throw std::runtime_error("Unsupported OPC UA security mode: " + mode);
    }


    OpcUaSecurityPolicy parseSecurityPolicy(const std::string& policy)
    {
        if (policy.empty() || policy == "Auto") {
            return OpcUaSecurityPolicy::Auto;
        }

        if (policy == "None") {
            return OpcUaSecurityPolicy::None;
        }

        if (policy == "Basic256") {
            return OpcUaSecurityPolicy::Basic256;
        }

        if (policy == "Basic256Sha256") {
            return OpcUaSecurityPolicy::Basic256Sha256;
        }

        throw std::runtime_error("Unsupported OPC UA security policy: " + policy);

    }


    OpcUaAuthentication parseAuthentication(const std::string& authentication)
    {
        if (authentication.empty() || authentication == "Auto") {
            return OpcUaAuthentication::Auto;
        }

        if (authentication == "Anonymous") {
            return OpcUaAuthentication::Anonymous;
        }

        if (authentication == "Username") {
            return OpcUaAuthentication::Username;
        }

        throw std::runtime_error("Unsupported OPC UA authentication method: " + authentication);

    }


    const char* toSecurityPolicyUri(OpcUaSecurityPolicy policy)
    {
        switch (policy){

            case OpcUaSecurityPolicy::Auto:
               return "";

            case OpcUaSecurityPolicy::None:
               return "http://opcfoundation.org/UA/SecurityPolicy#None";

            case OpcUaSecurityPolicy::Basic256:
               return "http://opcfoundation.org/UA/SecurityPolicy#Basic256";

            case OpcUaSecurityPolicy::Basic256Sha256:
               return "http://opcfoundation.org/UA/SecurityPolicy#Basic256Sha256";

        }

        throw std::runtime_error("Invalid OPC UA security policy");

    }


    bool hasSecurityPolicy(const UA_ClientConfig* rawConfig,const std::string& targetUri)
    {
        if (rawConfig == nullptr) {
            return false;
        }

        for (size_t i = 0; i < rawConfig->securityPoliciesSize; ++i) {

            const UA_String& policyUri = rawConfig->securityPolicies[i].policyUri;

            if (policyUri.data == nullptr) {
                continue;
            }

            if (policyUri.length == targetUri.size() && std::equal(
                targetUri.begin(),
                targetUri.end(),
                reinterpret_cast<const char*>(policyUri.data))) {
                    return true;
                }
        }

        return false;

    }

    // Minimum delay between two consecutive reconnection attempts.
    constexpr auto ReconnectCooldown = std::chrono::seconds(5);


    /**
     * @brief Retrieves and prints the security configuration of the server endpoints.
     *
     * @param endpointUrl The URL of the OPC UA server.
     */
    void printEndpoints(const std::string& endpointUrl){

        opcua::Client client;

        const auto endpoints = client.getEndpoints(endpointUrl);

        std::cout << "\n[OPC UA] Endpoints advertised by " << endpointUrl << '\n';

        for(const auto& endpoint : endpoints){

            // Print the endpoint URL.
            std::cout << "  Endpoint URL : " << endpoint.endpointUrl() << '\n';

            // Print the security policy URI supported by this endpoint.
            std::cout << "  Security policy : " << endpoint.securityPolicyUri() << '\n';

            // Print the message security mode as its numeric value.
            std::cout << "  Security mode : " << static_cast<int>(endpoint.securityMode()) << '\n';

            // Print the identity token policies supported by this endpoint
            std::cout << "  User token policies :\n";

            for(const auto& token : endpoint.userIdentityTokens()){

                // Print the identity token type.
                std::cout << "    Token type : " << static_cast<int>(token.tokenType()) << '\n';

                // Print the security policy URI associated with the identity token.
                std::cout << "    Token security policy : " << token.securityPolicyUri() << '\n';

            }

            std::cout << "-----------------------------------------\n";

        }

    }

}


OpcUaConnector::OpcUaConnector(OpcUaConnectorConfig config) : config_(std::move(config))
{

}


bool OpcUaConnector::connectSource(Source& source)
{

    try{

        source.certificate = loadBinaryFile(source.config.certificatePath);
        source.privateKey = loadBinaryFile((source.config.privateKeyPath));

        try{
            printEndpoints(source.config.endpoint);
        }
        catch(const std::exception& e){
            std::cerr << "[OPC-UA] Endpoints discovery failed for" << source.config.deviceId  << ": " << e.what() << '\n';
        }

        opcua::ClientConfig clientConfig(source.certificate, source.privateKey, {});

        auto* rawConfig = clientConfig.handle();

        std::cout << "[OPC-UA] Client security policies:" << std::endl;

        for(size_t i = 0; i < rawConfig->securityPoliciesSize; ++i){

            const UA_String& policyUri = rawConfig->securityPolicies[i].policyUri;

            if (policyUri.data == nullptr) {
                continue;
            }

            std::string uri(reinterpret_cast<const char*>(policyUri.data), policyUri.length);

            std::cout << "  - " << uri << std::endl;

        }

        const auto mode = parseSecurityMode(source.config.securityMode);
        const auto policy = parseSecurityPolicy(source.config.securityPolicy);

        clientConfig.setSecurityMode(mode);

        if (policy != OpcUaSecurityPolicy::Auto) {

            const std::string policyUri = toSecurityPolicyUri(policy);

            // Check whether the selected policy is compatible with the security mode.
            if (policy == OpcUaSecurityPolicy::None && mode != opcua::MessageSecurityMode::None) {
                throw std::runtime_error("SecurityPolicy None requires SecurityMode None");
            }

            if (policy != OpcUaSecurityPolicy::None && mode == opcua::MessageSecurityMode::None) {
                throw std::runtime_error("Basic256 and Basic256Sha256 require Sign or SignAndEncrypt");
            }

            // Check whether the policy is available in the current open62541 build.
            if (!hasSecurityPolicy(rawConfig, policyUri)) {
                throw std::runtime_error("Requested OPC UA security policy is not available in this open62541 build: " + policyUri);
            }

            // Set the selected policy in the native open62541 client configuration.
            UA_String nativePolicyUri = UA_STRING_ALLOC(policyUri.c_str());

            if (nativePolicyUri.data == nullptr || nativePolicyUri.length != policyUri.size()) {

                UA_String_clear(&nativePolicyUri);
                throw std::runtime_error("Failed to allocate OPC UA SecurityPolicy URI");

            }

            UA_String_clear(&rawConfig->securityPolicyUri);
            rawConfig->securityPolicyUri = nativePolicyUri;

        }

        std::cout << "[OPC-UA] Security mode for " << source.config.deviceId << ": " << source.config.securityMode << std::endl;

        std::cout << "[OPC-UA] Security policy for " << source.config.deviceId << ": " << source.config.securityPolicy << std::endl;

        UA_String_clear(&rawConfig->clientDescription.applicationUri);

        rawConfig->clientDescription.applicationUri = UA_STRING_ALLOC("urn:industrial-edge-gateway:opcua-probe");

        const auto authentication = parseAuthentication(source.config.authentication);

        bool useUsernameAuthentication = false;

        switch (authentication){

            case OpcUaAuthentication::Auto:

               useUsernameAuthentication = !source.config.username.empty();
               break;

            case OpcUaAuthentication::Anonymous:

               useUsernameAuthentication = false;
               break;

            case OpcUaAuthentication::Username:

               if (source.config.username.empty()){
                throw std::runtime_error("Username authentication requires a non-empty username");
               }

               useUsernameAuthentication = true;
               break;

            default:

               throw std::runtime_error("Invalid OPC UA authentication method");

        }

        if (useUsernameAuthentication){

            clientConfig.setUserIdentityToken(opcua::UserNameIdentityToken{
                source.config.username,
                source.config.password
            });
        }

        source.client = std::make_unique<opcua::Client>(std::move(clientConfig));
        source.client->connect(source.config.endpoint);

        bool sessionReady = false;

        for (int i = 0; i < 30 && !sessionReady; ++i){

            source.client->runIterate(10);
            sessionReady = source.client->isConnected();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        if(!sessionReady){
            throw std::runtime_error("OPC UA session was not established within the expected time");
        }

        source.connected = true;

        std::cout << "[OpcUaConnector] Session ready for " << source.config.deviceId << std::endl;

        return true;
    }
    catch(const std::exception& e){
        std::cerr << "[OpcUaConnector] Connection failed for " << source.config.deviceId << ": " << e.what() << std::endl;
        source.connected = false;

        // Reset the client so the next connection attempt starts from a clean state.
        source.client.reset();

        return false;
    }
}



bool OpcUaConnector::initialize()
{
    sources_.clear();

    for(const auto& srcConfig : config_.sources){

        Source source;
        source.config = srcConfig;

        // A connection failure is not fatal. The source remains registered
        // with connected set to false so collectData() can retry later.
        connectSource(source);

        sources_.push_back(std::move(source));
    }


    // The connector is considered initialized once all configured sources
    // have been registered, regardless of their current connection state.
    // Unavailable sources will be retried from collectData().
    return true;
}


Metric OpcUaConnector::readMetric(OpcUaConnector::Source& source, const OpcUaMetricConfig& metricConfig)
{
    Metric metric;

    metric.name = metricConfig.metricName;
    metric.datatype = metricConfig.dataType;
    metric.unit = metricConfig.unit;
    metric.timestamp = nowMillis();

    // Create a node reference from the configured NodeId.
    opcua::Node node(*source.client, opcua::NodeId::parse(metricConfig.nodeId));

    // Read the current value from the OPC UA server.
    auto variant = node.readValue();

    if(variant.empty()){
        throw std::runtime_error("Node or value not found on the OPC UA server");
    }

    switch(metricConfig.dataType){

        case MetricDataType::Boolean:

           if(!variant.isType<bool>()){
            throw std::runtime_error("Expected Boolean");
           }
           metric.value = variant.scalar<bool>();
           break;

        case MetricDataType::Integer:

           if(!variant.isType<std::int32_t>()){
            throw std::runtime_error("Expected Int32");
           }
           metric.value = variant.scalar<int32_t>();
           break;

        case MetricDataType::UInt32:

           if(!variant.isType<std::uint32_t>()){
            throw std::runtime_error("Expected UInt32");
           }
           metric.value = variant.scalar<std::uint32_t>();
           break;

        case MetricDataType::Double:

           if(variant.isType<float>()){
             metric.value = static_cast<double>(variant.scalar<float>());
           }
           else if(variant.isType<double>()){
             metric.value = variant.scalar<double>();
           }
           else if(variant.isType<int32_t>()){
             metric.value = static_cast<double>(variant.scalar<int32_t>());
           }
           else {
             throw std::runtime_error("Unable to convert OPC UA value to Double");
           }

           break;


        case MetricDataType::String:

           metric.value = std::string(variant.scalar<opcua::String>());
           break;
    }

    return metric;
}


std::vector<DeviceData> OpcUaConnector::collectData()
{
    std::vector<DeviceData> result;

    for (auto& source : sources_){

        // Check the connection state and attempt reconnection if necessary.
        if (!source.connected || !source.client || !source.client->isConnected()){

            auto now = std::chrono::steady_clock::now();

            if (now - source.lastReconnectAttempt < ReconnectCooldown){
                continue;
            }

            source.lastReconnectAttempt = now;

            if(!connectSource(source)){
                continue;
            }

        }

        try{
            source.client->runIterate(10);
        }
        catch(const std::exception& e)
        {
            std::cerr << "[OpcUaConnector] runIterate failled for " << source.config.deviceId << " : " << e.what() << std::endl;
            source.connected = false;
            continue;
        }

        DeviceData data;
        data.deviceId = source.config.deviceId;
        data.timestamp = nowMillis();

        for (const auto& metricConfig : source.config.metrics){

            try{
                source.client->runIterate(5);
                data.metrics.push_back(readMetric(source, metricConfig));
            }
            catch(const std::exception& e)
            {
                std::cerr << "[READ ERROR] " << metricConfig.metricName << " (" << metricConfig.nodeId << ") : " << e.what() << std::endl;
            }
        }

        if(!data.metrics.empty()){
            result.push_back(std::move(data));
        }
    }

    return result;
}


const char* OpcUaConnector::name() const
{
    return "OpcUaConnector";
}

OpcUaConnector::~OpcUaConnector() = default;
