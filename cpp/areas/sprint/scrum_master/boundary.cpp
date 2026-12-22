#include "boundary.hpp"
#include "actio/area.hpp"

namespace actio::sprint {
bool isPhaseWrite(std::string_view method, std::string_view path) {
    const auto literal = [&](std::string_view text) {
        if (!path.starts_with(text)) return false;
        path.remove_prefix(text.size());
        return true;
    };
    // One non-empty segment, up to but not including the next slash.
    const auto segment = [&] {
        const auto end = path.find('/');
        if (end == 0 || end == std::string_view::npos) return false;
        path.remove_prefix(end);
        return true;
    };
    if (!literal("/api/teams/") || !segment() || !literal("/planning/sprints/") || !segment() || !literal("/phase/"))
        return false;
    return (method == "PUT" && path == "context") || (method == "POST" && path == "decisions");
}

portus::Reply scrumMasterBoundary(portus::RequestContext& request, const portus::Next& next) {
    const auto& method = request.method;
    const bool reads = method == "GET" || method == "HEAD" || method == "OPTIONS";
    if (request.headers.find(scrumMasterHeader) && !reads && request.path.starts_with("/api/")
        && !isPhaseWrite(method, request.path))
        return privateJson(portus::Json::object({
            {"error", "スクラムマスター役はスプリントのフェーズ操作だけを実行できます"}}), 403);
    return next();
}
}
