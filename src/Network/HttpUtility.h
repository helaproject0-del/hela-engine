#pragma once

#include <string>
#include <vector>
#include <future>
#include <functional>
#include <iostream>
#include <fstream>
#include <windows.h>
#include <wininet.h>

#pragma comment(lib, "wininet.lib")

namespace Hela {

class HttpUtility {
public:
    static std::string HttpGet(const std::string& url, int timeoutMs = 8000) {
        std::string response;
        HINTERNET hInternet = InternetOpenA("HelaEngine/1.0", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
        if (!hInternet) return response;

        DWORD timeout = static_cast<DWORD>(timeoutMs);
        InternetSetOptionA(hInternet, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
        InternetSetOptionA(hInternet, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));

        HINTERNET hUrl = InternetOpenUrlA(hInternet, url.c_str(), nullptr, 0,
                                          INTERNET_FLAG_RELOAD | INTERNET_FLAG_SECURE | INTERNET_FLAG_NO_CACHE_WRITE, 0);
        if (hUrl) {
            char buffer[4096];
            DWORD bytesRead = 0;
            while (InternetReadFile(hUrl, buffer, sizeof(buffer) - 1, &bytesRead) && bytesRead > 0) {
                buffer[bytesRead] = '\0';
                response.append(buffer, bytesRead);
            }
            InternetCloseHandle(hUrl);
        }
        InternetCloseHandle(hInternet);
        return response;
    }

    static std::string HttpPostJson(const std::string& url, const std::string& jsonPayload, int timeoutMs = 12000) {
        std::string response;
        HINTERNET hInternet = InternetOpenA("HelaEngine/1.0", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
        if (!hInternet) return response;

        DWORD timeout = static_cast<DWORD>(timeoutMs);
        InternetSetOptionA(hInternet, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
        InternetSetOptionA(hInternet, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
        InternetSetOptionA(hInternet, INTERNET_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));

        // Parse host and path
        std::string host;
        std::string path;
        INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
        DWORD flags = INTERNET_FLAG_SECURE | INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE |
                      INTERNET_FLAG_IGNORE_CERT_CN_INVALID | INTERNET_FLAG_IGNORE_CERT_DATE_INVALID;

        std::string prefix = "https://";
        if (url.rfind(prefix, 0) == 0) {
            std::string rem = url.substr(prefix.length());
            size_t slashPos = rem.find('/');
            if (slashPos != std::string::npos) {
                host = rem.substr(0, slashPos);
                path = rem.substr(slashPos);
            } else {
                host = rem;
                path = "/";
            }
        } else {
            InternetCloseHandle(hInternet);
            return response;
        }

        HINTERNET hConnect = InternetConnectA(hInternet, host.c_str(), port, nullptr, nullptr, INTERNET_SERVICE_HTTP, 0, 0);
        if (hConnect) {
            HINTERNET hRequest = HttpOpenRequestA(hConnect, "POST", path.c_str(), nullptr, nullptr, nullptr, flags, 0);
            if (hRequest) {
                DWORD secFlags = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_REVOCATION |
                                 SECURITY_FLAG_IGNORE_CERT_CN_INVALID | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID;
                InternetSetOptionA(hRequest, INTERNET_OPTION_SECURITY_FLAGS, &secFlags, sizeof(secFlags));

                std::string headers = "Content-Type: application/json\r\nAccept: application/json\r\n";
                BOOL sent = HttpSendRequestA(hRequest, headers.c_str(), static_cast<DWORD>(headers.length()),
                                            (void*)jsonPayload.data(), static_cast<DWORD>(jsonPayload.length()));
                if (sent) {
                    char buffer[4096];
                    DWORD bytesRead = 0;
                    while (InternetReadFile(hRequest, buffer, sizeof(buffer) - 1, &bytesRead) && bytesRead > 0) {
                        buffer[bytesRead] = '\0';
                        response.append(buffer, bytesRead);
                    }
                }
                InternetCloseHandle(hRequest);
            }
            InternetCloseHandle(hConnect);
        }
        InternetCloseHandle(hInternet);
        return response;
    }

    static bool HttpDownloadFile(const std::string& url, const std::string& destinationPath) {
        HINTERNET hInternet = InternetOpenA("HelaEngine/1.0", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
        if (!hInternet) return false;

        HINTERNET hUrl = InternetOpenUrlA(hInternet, url.c_str(), nullptr, 0,
                                          INTERNET_FLAG_RELOAD | INTERNET_FLAG_SECURE | INTERNET_FLAG_NO_CACHE_WRITE, 0);
        if (!hUrl) {
            InternetCloseHandle(hInternet);
            return false;
        }

        DWORD statusCode = 0;
        DWORD statusSize = sizeof(statusCode);
        if (HttpQueryInfoA(hUrl, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &statusCode, &statusSize, nullptr)) {
            if (statusCode < 200 || statusCode >= 300) {
                InternetCloseHandle(hUrl);
                InternetCloseHandle(hInternet);
                return false;
            }
        }

        std::ofstream outFile(destinationPath, std::ios::binary);
        if (!outFile.is_open()) {
            InternetCloseHandle(hUrl);
            InternetCloseHandle(hInternet);
            return false;
        }

        char buffer[8192];
        DWORD bytesRead = 0;
        bool success = true;
        size_t totalBytes = 0;

        while (InternetReadFile(hUrl, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
            outFile.write(buffer, bytesRead);
            totalBytes += bytesRead;
            if (!outFile.good()) {
                success = false;
                break;
            }
        }

        outFile.close();
        InternetCloseHandle(hUrl);
        InternetCloseHandle(hInternet);

        if (!success || totalBytes == 0) {
            std::error_code ec;
            std::filesystem::remove(destinationPath, ec);
            return false;
        }

        return true;
    }

    static void HttpGetAsync(const std::string& url, std::function<void(bool success, std::string response)> callback) {
        std::thread([url, callback]() {
            std::string res = HttpGet(url);
            if (callback) {
                callback(!res.empty(), res);
            }
        }).detach();
    }

    static void HttpPostJsonAsync(const std::string& url, const std::string& jsonPayload,
                                  std::function<void(bool success, std::string response)> callback) {
        std::thread([url, jsonPayload, callback]() {
            std::string res = HttpPostJson(url, jsonPayload);
            if (callback) {
                callback(!res.empty(), res);
            }
        }).detach();
    }
};

} // namespace Hela
