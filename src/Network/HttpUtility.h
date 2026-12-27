#pragma once

#include <string>
#include <vector>
#include <future>
#include <functional>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <thread>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <memory>
#include <new>
#include <windows.h>
#include <wininet.h>

#pragma comment(lib, "wininet.lib")

namespace Hela {

// Small, dependency-free HTTP helper built on WinINet.
//
// Security notes:
//  - TLS certificate validation is left ENABLED. Never add
//    INTERNET_FLAG_IGNORE_CERT_* or SECURITY_FLAG_IGNORE_* here.
//  - Secrets (API keys) must be sent in an HTTP header, never in the URL.
//  - Async work runs on a managed worker pool. Completion callbacks are
//    queued and executed on the main thread by PumpCallbacks(); this keeps
//    scene/UI mutations off worker threads.
class HttpUtility {
private:
    class AsyncDispatcher {
    public:
        AsyncDispatcher() {
            const unsigned int hw = std::thread::hardware_concurrency();
            const unsigned int count = hw >= 4 ? 2u : 1u;
            for (unsigned int i = 0; i < count; ++i) {
                m_Workers.emplace_back([this]() { WorkerLoop(); });
            }
        }

        ~AsyncDispatcher() {
            {
                std::lock_guard<std::mutex> lock(m_Mutex);
                m_Stop = true;
            }
            m_Cond.notify_all();
            for (auto& worker : m_Workers) {
                if (worker.joinable()) worker.join();
            }
        }

        void Submit(std::function<void()> task) {
            {
                std::lock_guard<std::mutex> lock(m_Mutex);
                m_Tasks.push(std::move(task));
            }
            m_Cond.notify_one();
        }

        void EnqueueMain(std::function<void()> callback) {
            std::lock_guard<std::mutex> lock(m_MainMutex);
            m_MainCallbacks.push(std::move(callback));
        }

        void PumpMain() {
            std::queue<std::function<void()>> pending;
            {
                std::lock_guard<std::mutex> lock(m_MainMutex);
                std::swap(pending, m_MainCallbacks);
            }
            while (!pending.empty()) {
                if (pending.front()) {
                    try {
                        pending.front()();
                    } catch (const std::exception& e) {
                        std::cerr << "[HELA HTTP] Main callback error: " << e.what() << std::endl;
                    } catch (...) {
                        std::cerr << "[HELA HTTP] Main callback failed with unknown exception." << std::endl;
                    }
                }
                pending.pop();
            }
        }

    private:
        void WorkerLoop() {
            for (;;) {
                std::function<void()> task;
                {
                    std::unique_lock<std::mutex> lock(m_Mutex);
                    m_Cond.wait(lock, [this]() { return m_Stop || !m_Tasks.empty(); });
                    if (m_Stop && m_Tasks.empty()) return;
                    task = std::move(m_Tasks.front());
                    m_Tasks.pop();
                }
                if (task) {
                    try {
                        task();
                    } catch (const std::exception& e) {
                        std::cerr << "[HELA HTTP] Async worker error: " << e.what() << std::endl;
                    } catch (...) {
                        std::cerr << "[HELA HTTP] Async worker failed with unknown exception." << std::endl;
                    }
                }
            }
        }

        std::vector<std::thread> m_Workers;
        std::queue<std::function<void()>> m_Tasks;
        std::mutex m_Mutex;
        std::condition_variable m_Cond;
        bool m_Stop = false;

        std::queue<std::function<void()>> m_MainCallbacks;
        std::mutex m_MainMutex;
    };

    static AsyncDispatcher& Dispatcher() {
        // Intentionally leaked: keeps the worker pool alive through static
        // destruction so late callbacks cannot touch a destroyed dispatcher.
        static AsyncDispatcher* dispatcher = new AsyncDispatcher();
        return *dispatcher;
    }

public:
    // Call once per frame from the main thread (before UI/scene update).
    static void PumpCallbacks() {
        Dispatcher().PumpMain();
    }

    // Queue arbitrary background work on the managed worker pool.
    static void RunAsync(std::function<void()> task) {
        if (task) Dispatcher().Submit(std::move(task));
    }

    // Queue a callback to run on the main thread on the next PumpCallbacks().
    static void RunOnMainThread(std::function<void()> callback) {
        if (callback) Dispatcher().EnqueueMain(std::move(callback));
    }

    static std::string HttpGet(const std::string& url, int timeoutMs = 8000) {
        return HttpGetWithHeaders(url, "", timeoutMs);
    }

    static std::string HttpGetWithHeaders(const std::string& url, const std::string& extraHeaders, int timeoutMs = 8000) {
        std::string response;
        HINTERNET hInternet = InternetOpenA("HelaEngine/1.0", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
        if (!hInternet) return response;

        DWORD timeout = static_cast<DWORD>(timeoutMs);
        InternetSetOptionA(hInternet, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
        InternetSetOptionA(hInternet, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));

        const char* headersPtr = extraHeaders.empty() ? nullptr : extraHeaders.c_str();
        DWORD headersLen = extraHeaders.empty() ? 0 : static_cast<DWORD>(extraHeaders.length());

        HINTERNET hUrl = InternetOpenUrlA(hInternet, url.c_str(), headersPtr, headersLen,
                                          INTERNET_FLAG_RELOAD | INTERNET_FLAG_SECURE | INTERNET_FLAG_NO_CACHE_WRITE, 0);
        if (hUrl) {
            constexpr size_t kMaxInMemoryResponseBytes = 64u * 1024u * 1024u;
            char buffer[4096];
            DWORD bytesRead = 0;
            try {
                while (InternetReadFile(hUrl, buffer, sizeof(buffer) - 1, &bytesRead) && bytesRead > 0) {
                    if (response.size() + bytesRead > kMaxInMemoryResponseBytes) {
                        std::cerr << "[HELA HTTP] GET response exceeded 64 MB cap; truncating." << std::endl;
                        response.clear();
                        break;
                    }
                    buffer[bytesRead] = '\0';
                    response.append(buffer, bytesRead);
                }
            } catch (const std::bad_alloc&) {
                std::cerr << "[HELA HTTP] Out of memory reading GET response for " << url << std::endl;
                response.clear();
            }
            InternetCloseHandle(hUrl);
        }
        InternetCloseHandle(hInternet);
        return response;
    }

    struct HttpResponse {
        bool TransportOk = false;
        int StatusCode = 0;
        std::string Body;
        std::string Error;
    };

    static std::string HttpPostJson(const std::string& url, const std::string& jsonPayload, int timeoutMs = 12000) {
        return HttpPostJsonWithHeaders(url, jsonPayload, std::string(), timeoutMs);
    }

    // extraHeaders must use CRLF line endings, e.g. "x-goog-api-key: ...\r\n".
    // Supports HTTPS globally (TLS validation always enabled) and plain HTTP strictly on localhost/127.0.0.1.
    static HttpResponse HttpPostJsonDetailed(const std::string& url, const std::string& jsonPayload,
                                             const std::string& extraHeaders = "", int timeoutMs = 45000) {
        HttpResponse out;

        std::string host;
        std::string path;
        INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
        DWORD flags = INTERNET_FLAG_SECURE | INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE;
        bool isHttps = false;

        if (url.rfind("https://", 0) == 0) {
            isHttps = true;
            std::string rem = url.substr(8);
            size_t slashPos = rem.find('/');
            host = (slashPos != std::string::npos) ? rem.substr(0, slashPos) : rem;
            path = (slashPos != std::string::npos) ? rem.substr(slashPos) : "/";
        } else if (url.rfind("http://", 0) == 0) {
            isHttps = false;
            port = INTERNET_DEFAULT_HTTP_PORT;
            flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE;
            std::string rem = url.substr(7);
            size_t slashPos = rem.find('/');
            host = (slashPos != std::string::npos) ? rem.substr(0, slashPos) : rem;
            path = (slashPos != std::string::npos) ? rem.substr(slashPos) : "/";
        } else {
            out.Error = "Unsupported URL scheme (must be https:// or local http://)";
            return out;
        }

        size_t colonPos = host.rfind(':');
        if (colonPos != std::string::npos && host.find(']') == std::string::npos) {
            try {
                int parsedPort = std::stoi(host.substr(colonPos + 1));
                if (parsedPort > 0 && parsedPort <= 65535) {
                    port = static_cast<INTERNET_PORT>(parsedPort);
                    host = host.substr(0, colonPos);
                }
            } catch (...) {}
        }

        if (!isHttps && host != "127.0.0.1" && host != "localhost") {
            out.Error = "Plain HTTP is only permitted for loopback hosts (127.0.0.1 / localhost)";
            return out;
        }

        HINTERNET hInternet = InternetOpenA("HelaEngine/1.0", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
        if (!hInternet) {
            out.Error = "InternetOpenA failed";
            return out;
        }

        DWORD timeout = static_cast<DWORD>(timeoutMs);
        InternetSetOptionA(hInternet, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
        InternetSetOptionA(hInternet, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
        InternetSetOptionA(hInternet, INTERNET_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));

        HINTERNET hConnect = InternetConnectA(hInternet, host.c_str(), port, nullptr, nullptr, INTERNET_SERVICE_HTTP, 0, 0);
        if (!hConnect) {
            out.Error = "Failed to connect to " + host + ":" + std::to_string(port);
            InternetCloseHandle(hInternet);
            return out;
        }

        HINTERNET hRequest = HttpOpenRequestA(hConnect, "POST", path.c_str(), nullptr, nullptr, nullptr, flags, 0);
        if (!hRequest) {
            out.Error = "HttpOpenRequestA failed";
            InternetCloseHandle(hConnect);
            InternetCloseHandle(hInternet);
            return out;
        }

        std::string headers = "Content-Type: application/json\r\nAccept: application/json\r\n";
        if (!extraHeaders.empty()) {
            headers += extraHeaders;
            if (headers.size() < 2 || headers[headers.size() - 2] != '\r' || headers.back() != '\n') {
                headers += "\r\n";
            }
        }
        BOOL sent = HttpSendRequestA(hRequest, headers.c_str(), static_cast<DWORD>(headers.length()),
                                     (void*)jsonPayload.data(), static_cast<DWORD>(jsonPayload.length()));
        if (sent) {
            out.TransportOk = true;
            DWORD statusCode = 0;
            DWORD statusSize = sizeof(statusCode);
            if (HttpQueryInfoA(hRequest, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &statusCode, &statusSize, nullptr)) {
                out.StatusCode = static_cast<int>(statusCode);
            }
            constexpr size_t kMaxInMemoryResponseBytes = 64u * 1024u * 1024u;
            char buffer[4096];
            DWORD bytesRead = 0;
            try {
                while (InternetReadFile(hRequest, buffer, sizeof(buffer) - 1, &bytesRead) && bytesRead > 0) {
                    if (out.Body.size() + bytesRead > kMaxInMemoryResponseBytes) {
                        out.Error = "Response exceeded 64 MB in-memory limit";
                        out.Body.clear();
                        break;
                    }
                    buffer[bytesRead] = '\0';
                    out.Body.append(buffer, bytesRead);
                }
            } catch (const std::bad_alloc&) {
                out.Error = "Out of memory reading HTTP response";
                out.Body.clear();
            }
        } else {
            out.Error = "HttpSendRequestA failed (WinError " + std::to_string(GetLastError()) + ")";
        }

        InternetCloseHandle(hRequest);
        InternetCloseHandle(hConnect);
        InternetCloseHandle(hInternet);
        return out;
    }

    // extraHeaders must use CRLF line endings, e.g. "x-goog-api-key: ...\r\n".
    static std::string HttpPostJsonWithHeaders(const std::string& url, const std::string& jsonPayload,
                                               const std::string& extraHeaders, int timeoutMs = 12000) {
        return HttpPostJsonDetailed(url, jsonPayload, extraHeaders, timeoutMs).Body;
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
        HttpGetWithHeadersAsync(url, "", std::move(callback));
    }

    static void HttpGetWithHeadersAsync(const std::string& url, const std::string& extraHeaders,
                                        std::function<void(bool success, std::string response)> callback) {
        Dispatcher().Submit([url, extraHeaders, callback = std::move(callback)]() mutable {
            std::string res = HttpGetWithHeaders(url, extraHeaders);
            if (!callback) return;
            Dispatcher().EnqueueMain([callback = std::move(callback), res = std::move(res)]() mutable {
                callback(!res.empty(), std::move(res));
            });
        });
    }

    static void HttpPostJsonAsync(const std::string& url, const std::string& jsonPayload,
                                  std::function<void(bool success, std::string response)> callback) {
        HttpPostJsonWithHeadersAsync(url, jsonPayload, std::string(), std::move(callback));
    }

    static void HttpPostJsonWithHeadersAsync(const std::string& url, const std::string& jsonPayload,
                                             const std::string& extraHeaders,
                                             std::function<void(bool success, std::string response)> callback) {
        Dispatcher().Submit([url, jsonPayload, extraHeaders, callback = std::move(callback)]() mutable {
            std::string res = HttpPostJsonWithHeaders(url, jsonPayload, extraHeaders);
            if (!callback) return;
            Dispatcher().EnqueueMain([callback = std::move(callback), res = std::move(res)]() mutable {
                callback(!res.empty(), std::move(res));
            });
        });
    }
};

} // namespace Hela
