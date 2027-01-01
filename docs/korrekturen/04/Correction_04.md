# Correction 04 – Configurable OPC UA Authentication

## 1. Initial problem

The OPC UA connector previously inferred the authentication method from the username field:

- A non-empty username implicitly enabled Username/Password authentication.
- An empty username implicitly resulted in Anonymous authentication.

This behavior did not allow the authentication method to be explicitly selected in the configuration.

## 2. Implemented solution

An explicit `authentication` property was added to `OpcUaSourceConfig`.

Three authentication modes are supported:

| Mode | Behaviour |
|---|---|
| `Auto` | Preserves the previous behaviour based on whether the username is empty. |
| `Anonymous` | Uses anonymous authentication, regardless of configured username or password values. |
| `Username` | Uses Username/Password authentication. A non-empty username is required. |

The default value is `Auto`, ensuring backward compatibility with existing configuration files.

An empty password is permitted because some OPC UA servers may accept it.

## 3. Configuration example

Explicit Username/Password authentication:

```json
{
  "authentication": "Username",
  "username": "example-user",
  "password": ""
}
```

Explicit anonymous authentication:

```json
{
  "authentication": "Anonymous"
}
```

If the `authentication` property is omitted, the Gateway uses `Auto`.

## 4. Code changes

The following files were modified:

- `gateway/include/OpcUaConfig.h`
  - Added the `OpcUaAuthentication` enum.
  - Added the `authentication` property with the default value `Auto`.

- `gateway/src/ConfigLoader.cpp`
  - Loads the optional authentication property.
  - Validates the supported values: `Auto`, `Anonymous`, and `Username`.
  - Rejects unknown authentication methods.

- `gateway/src/OpcUaConnector.cpp`
  - Converts the configured authentication method into the corresponding internal enum.
  - Selects the authentication behaviour explicitly.
  - Configures the UsernameIdentityToken only when Username authentication is selected.
  - Rejects Username authentication if the username is empty.

- `gateway/tests/test_config_loader.cpp`
  - Added tests for the default authentication mode.
  - Added tests for explicit Anonymous and Username configuration.
  - Added a test for an unsupported authentication method.

## 5. Validation

Build:

```powershell
cmake --build build --config Debug
```

Tests:

```powershell
ctest --test-dir build -C Debug --output-on-failure
```

Result:

- ConfigLoaderTests: Passed
- MqttMappingTests: Passed
- Total: 2/2 test suites passed.

`git diff --check` also completed without errors.

These tests validate configuration parsing and authentication-mode validation. They do not constitute a complete end-to-end authentication test against an OPC UA server.

## 6. Scope and limitations

This correction focuses on explicit OPC UA authentication configuration.

The following aspects are not changed by this correction:

- Per-source certificate and private-key configuration.
- Configurable applicationUri.
- Extraction of the OPC UA connection logic into a shared library.
- End-to-end authentication validation against all target OPC UA servers.

These aspects remain separate implementation tasks.

## 7. Technical references

- OPC Foundation, OPC UA Part 4 – Services, section 7.40: UserIdentityToken parameters
  https://reference.opcfoundation.org/specs/OPC-10000-4/7.40

- open62541 documentation – Authentication
  https://open62541.org/doc/v1.5.8/security/authentication.html

- open62541 documentation – Client
  https://open62541.org/doc/master/client.html
