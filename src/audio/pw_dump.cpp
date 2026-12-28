#include "pw_dump.hpp"

#include <glaze/json.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Audio {
    namespace {
        constexpr std::size_t MAX_PENDING_BYTES = std::size_t{64} << 20;

        template <auto Opts>
        bool prepareFlexRead(glz::is_context auto&& ctx, auto&& it, auto end) noexcept {
            if constexpr (!glz::check_ws_handled(Opts)) {
                if (glz::skip_ws<Opts>(ctx, it, end))
                    return false;
            }
            if constexpr (!Opts.null_terminated) {
                if (it == end) [[unlikely]] {
                    ctx.error = glz::error_code::end_reached;
                    return false;
                }
            }
            return true;
        }

        // Accepts a JSON number or a decimal string; PulseAudio clients send props as strings.
        // Unexpected JSON types are skipped so unrelated PipeWire objects never fail a batch.
        struct SFlexInt {
            std::optional<int64_t> value;
        };

        struct SFlexString {
            std::string value;
        };

        struct SFlexBool {
            bool value = false;
        };

        struct SFlexDouble {
            std::optional<double> value;
        };

        template <typename T>
        struct SFlexOptionalObject {
            std::optional<T> value;
        };

        template <typename T>
        struct SFlexOptionalArray {
            std::optional<std::vector<T>> value;
        };

        struct SRawProps {
            SFlexString api;
            SFlexString appName;
            SFlexString binary;
            SFlexString appId;
            SFlexString portalAppId;
            SFlexString mediaClass;
            SFlexString mediaName;
            SFlexInt    processId;
            SFlexInt    secPid;
            SFlexInt    x11Xid;
            SFlexInt    clientId;

            struct glaze {
                using T                     = SRawProps;
                static constexpr auto value = glz::object(
                    "client.api", &T::api, "application.name", &T::appName,
                    "application.process.binary", &T::binary, "application.id", &T::appId,
                    "pipewire.access.portal.app_id", &T::portalAppId, "media.class", &T::mediaClass,
                    "media.name", &T::mediaName, "application.process.id", &T::processId,
                    "pipewire.sec.pid", &T::secPid, "window.x11.xid", &T::x11Xid, "client.id",
                    &T::clientId);
            };
        };

        struct SRawParamProps {
            SFlexBool                       mute;
            SFlexBool                       softMute;
            SFlexOptionalArray<SFlexDouble> channelVolumes;

            struct glaze {
                using T = SRawParamProps;
                static constexpr auto value =
                    glz::object("mute", &T::mute, "softMute", &T::softMute, "channelVolumes",
                                &T::channelVolumes);
            };
        };

        struct SRawParams {
            SFlexOptionalArray<SRawParamProps> props;

            struct glaze {
                using T                     = SRawParams;
                static constexpr auto value = glz::object("Props", &T::props);
            };
        };

        struct SRawInfo {
            SFlexString                     state;
            SFlexOptionalObject<SRawProps>  props;
            SFlexOptionalObject<SRawParams> params;

            struct glaze {
                using T = SRawInfo;
                static constexpr auto value =
                    glz::object("state", &T::state, "props", &T::props, "params", &T::params);
            };
        };

        struct SRawRecord {
            SFlexInt                      id;
            SFlexString                   type;
            SFlexOptionalObject<SRawInfo> info;

            struct glaze {
                using T = SRawRecord;
                static constexpr auto value =
                    glz::object("id", &T::id, "type", &T::type, "info", &T::info);
            };
        };
    }
}

template <>
struct glz::from<glz::JSON, Audio::SFlexInt> {
    template <auto Opts>
    static void op(Audio::SFlexInt& value, glz::is_context auto&& ctx, auto&& it, auto end) {
        if (!Audio::prepareFlexRead<Opts>(ctx, it, end))
            return;
        if (*it == '"') {
            ctx.scratch.clear();
            glz::parse<glz::JSON>::op<glz::ws_handled<Opts>()>(ctx.scratch, ctx, it, end);
            if (ctx.error != glz::error_code::none) [[unlikely]]
                return;
            int64_t    parsed = 0;
            const auto RESULT = std::from_chars(ctx.scratch.data(),
                                                ctx.scratch.data() + ctx.scratch.size(), parsed);
            if (RESULT.ec == std::errc{} && RESULT.ptr == ctx.scratch.data() + ctx.scratch.size())
                value.value = parsed;
            else
                value.value.reset();
            return;
        }
        if ((*it >= '0' && *it <= '9') || *it == '-') {
            double number = 0.0;
            glz::parse<glz::JSON>::op<glz::ws_handled<Opts>()>(number, ctx, it, end);
            if (ctx.error != glz::error_code::none) [[unlikely]]
                return;
            if (std::isfinite(number) &&
                number >= static_cast<double>(std::numeric_limits<int64_t>::min()) &&
                number < 9223372036854775808.0)
                value.value = static_cast<int64_t>(number);
            else
                value.value.reset();
            return;
        }
        value.value.reset();
        glz::skip_value<glz::JSON>::op<glz::ws_handled<Opts>()>(ctx, it, end);
    }
};

template <>
struct glz::from<glz::JSON, Audio::SFlexString> {
    template <auto Opts>
    static void op(Audio::SFlexString& value, glz::is_context auto&& ctx, auto&& it, auto end) {
        if (!Audio::prepareFlexRead<Opts>(ctx, it, end))
            return;
        if (*it == '"') {
            glz::parse<glz::JSON>::op<glz::ws_handled<Opts>()>(value.value, ctx, it, end);
            return;
        }
        value.value.clear();
        glz::skip_value<glz::JSON>::op<glz::ws_handled<Opts>()>(ctx, it, end);
    }
};

template <>
struct glz::from<glz::JSON, Audio::SFlexBool> {
    template <auto Opts>
    static void op(Audio::SFlexBool& value, glz::is_context auto&& ctx, auto&& it, auto end) {
        if (!Audio::prepareFlexRead<Opts>(ctx, it, end))
            return;
        if (*it == 't' || *it == 'f') {
            glz::parse<glz::JSON>::op<glz::ws_handled<Opts>()>(value.value, ctx, it, end);
            return;
        }
        value.value = false;
        glz::skip_value<glz::JSON>::op<glz::ws_handled<Opts>()>(ctx, it, end);
    }
};

template <>
struct glz::from<glz::JSON, Audio::SFlexDouble> {
    template <auto Opts>
    static void op(Audio::SFlexDouble& value, glz::is_context auto&& ctx, auto&& it, auto end) {
        if (!Audio::prepareFlexRead<Opts>(ctx, it, end))
            return;
        if ((*it >= '0' && *it <= '9') || *it == '-') {
            double number = 0.0;
            glz::parse<glz::JSON>::op<glz::ws_handled<Opts>()>(number, ctx, it, end);
            if (ctx.error != glz::error_code::none) [[unlikely]]
                return;
            value.value = number;
            return;
        }
        value.value.reset();
        glz::skip_value<glz::JSON>::op<glz::ws_handled<Opts>()>(ctx, it, end);
    }
};

template <typename T>
struct glz::from<glz::JSON, Audio::SFlexOptionalObject<T>> {
    template <auto Opts>
    static void op(Audio::SFlexOptionalObject<T>& value, glz::is_context auto&& ctx, auto&& it,
                   auto end) {
        if (!Audio::prepareFlexRead<Opts>(ctx, it, end))
            return;
        if (*it == '{') {
            value.value.emplace();
            glz::parse<glz::JSON>::op<glz::ws_handled<Opts>()>(*value.value, ctx, it, end);
            return;
        }
        value.value.reset();
        glz::skip_value<glz::JSON>::op<glz::ws_handled<Opts>()>(ctx, it, end);
    }
};

template <typename T>
struct glz::from<glz::JSON, Audio::SFlexOptionalArray<T>> {
    template <auto Opts>
    static void op(Audio::SFlexOptionalArray<T>& value, glz::is_context auto&& ctx, auto&& it,
                   auto end) {
        if (!Audio::prepareFlexRead<Opts>(ctx, it, end))
            return;
        if (*it == '[') {
            value.value.emplace();
            glz::parse<glz::JSON>::op<glz::ws_handled<Opts>()>(*value.value, ctx, it, end);
            return;
        }
        value.value.reset();
        glz::skip_value<glz::JSON>::op<glz::ws_handled<Opts>()>(ctx, it, end);
    }
};

namespace Audio {
    namespace {
        std::optional<Pid> toPid(const SFlexInt& raw) {
            if (!raw.value || *raw.value <= 0 || *raw.value > std::numeric_limits<Pid>::max())
                return std::nullopt;
            return static_cast<Pid>(*raw.value);
        }

        std::optional<uint32_t> toId(const SFlexInt& raw) {
            if (!raw.value || *raw.value < 0 || *raw.value > std::numeric_limits<uint32_t>::max())
                return std::nullopt;
            return static_cast<uint32_t>(*raw.value);
        }

        CPwDumpReader::SProps readProps(SRawProps& props) {
            auto appId = std::move(props.appId.value);
            if (appId.empty())
                appId = std::move(props.portalAppId.value);
            return {
                .api       = std::move(props.api.value),
                .appName   = std::move(props.appName.value),
                .binary    = std::move(props.binary.value),
                .appId     = std::move(appId),
                .mediaName = std::move(props.mediaName.value),
                .processId = toPid(props.processId),
                .secPid    = toPid(props.secPid),
                .x11Xid    = toId(props.x11Xid),
                .clientId  = toId(props.clientId),
            };
        }

        // Running and not silenced by mute or zero volume. Missing volume params count as
        // audible; only explicit evidence silences a stream.
        bool audible(const SRawInfo& info) {
            if (info.state.value != "running")
                return false;

            if (!info.params.value || !info.params.value->props.value)
                return true;
            for (const auto& entry : *info.params.value->props.value) {
                if (entry.mute.value || entry.softMute.value)
                    return false;
                if (!entry.channelVolumes.value)
                    continue;
                if (std::ranges::none_of(*entry.channelVolumes.value,
                                         [](const SFlexDouble& volume) {
                                             return volume.value && *volume.value > 0.0;
                                         }))
                    return false;
            }
            return true;
        }

        template <typename T>
        T firstSet(const T& primary, const T& fallback) {
            if constexpr (std::is_same_v<T, std::string>)
                return primary.empty() ? fallback : primary;
            else
                return primary ? primary : fallback;
        }
    }

    std::expected<bool, std::string> CPwDumpReader::feed(std::string_view  bytes,
                                                         Clock::time_point now) {
        pending.append(bytes);

        bool        applied   = false;
        std::size_t consumed  = 0;
        std::size_t lineStart = 0;
        while (true) {
            const auto NEWLINE = pending.find('\n', lineStart);
            if (NEWLINE == std::string::npos)
                break;
            const std::string_view LINE(pending.data() + lineStart, NEWLINE - lineStart);
            lineStart = NEWLINE + 1;
            if (LINE != "]" && LINE != "]\r")
                continue;

            const std::string_view BATCH(pending.data() + consumed, lineStart - consumed);
            consumed = lineStart;
            // The initial dump describes pre-existing streams, regardless of which adapter starts first.
            auto result = applyBatch(BATCH, initial ? Clock::time_point{} : now);
            if (!result) {
                if (consumed == pending.size())
                    pending.clear();
                else
                    pending.erase(0, consumed);
                return std::unexpected(std::move(result.error()));
            }
            initial = false;
            applied = true;
        }

        if (consumed == pending.size())
            pending.clear();
        else if (consumed > 0)
            pending.erase(0, consumed);

        if (pending.size() > MAX_PENDING_BYTES)
            return std::unexpected("pw-dump batch exceeds 64 MiB without a terminator");
        if (!applied)
            return false;
        auto next = computeStreams();
        if (next == streams)
            return false;
        streams = std::move(next);
        return true;
    }

    std::expected<void, std::string> CPwDumpReader::applyBatch(std::string_view  json,
                                                               Clock::time_point now) {
        constexpr glz::opts     OPTS{.null_terminated = false, .error_on_unknown_keys = false};
        std::vector<SRawRecord> batch;
        if (const auto ERROR = glz::read<OPTS>(batch, json))
            return std::unexpected(
                std::format("unreadable pw-dump batch: {}", glz::format_error(ERROR, json)));

        for (auto& record : batch) {
            const auto ID = toId(record.id);
            if (!ID)
                continue;
            if (!record.info.value) {
                nodes.erase(*ID);
                clients.erase(*ID);
                continue;
            }

            auto& info = *record.info.value;
            if (record.type.value == "PipeWire:Interface:Client" && info.props.value)
                clients.insert_or_assign(*ID, readProps(*info.props.value));
            else if (record.type.value == "PipeWire:Interface:Node" && info.props.value &&
                     info.props.value->mediaClass.value == "Stream/Output/Audio") {
                auto& node         = nodes[*ID];
                node.props         = readProps(*info.props.value);
                const bool AUDIBLE = audible(info);
                if (AUDIBLE && !node.audible)
                    node.activeSince = now;
                node.audible = AUDIBLE;
            } else if (record.type.value == "PipeWire:Interface:Node")
                nodes.erase(*ID);
        }
        return {};
    }

    std::vector<SStream> CPwDumpReader::computeStreams() const {
        std::vector<SStream> result;
        result.reserve(nodes.size());
        for (const auto& [nodeId, node] : nodes) {
            if (!node.audible)
                continue;

            const SProps* client = nullptr;
            if (node.props.clientId) {
                const auto IT = clients.find(*node.props.clientId);
                client        = IT == clients.end() ? nullptr : &IT->second;
            }
            static const SProps NONE;
            const auto&         C = client ? *client : NONE;
            const auto&         N = node.props;

            // pipewire-pulse clients carry the server's PID in pipewire.sec.pid, so the
            // application's own claim is the better evidence there.
            const auto PROCESS_ID = firstSet(N.processId, C.processId);
            const auto PID        = firstSet(N.api, C.api) == "pipewire-pulse" ?
                       PROCESS_ID :
                       firstSet(firstSet(C.secPid, N.secPid), PROCESS_ID);

            result.push_back({
                .id          = nodeId,
                .pid         = PID.value_or(0),
                .appName     = firstSet(N.appName, C.appName),
                .binary      = firstSet(N.binary, C.binary),
                .appId       = firstSet(N.appId, C.appId),
                .mediaName   = N.mediaName,
                .x11Xid      = firstSet(N.x11Xid, C.x11Xid),
                .activeSince = node.activeSince,
            });
        }
        std::ranges::sort(result, {}, &SStream::id);
        return result;
    }

    const std::vector<SStream>& CPwDumpReader::audibleStreams() const {
        return streams;
    }

    void CPwDumpReader::clear() {
        pending.clear();
        initial = true;
        nodes.clear();
        clients.clear();
        streams.clear();
    }
}
