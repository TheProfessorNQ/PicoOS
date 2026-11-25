#ifndef PICOOS_CALCULATOR_WORKSPACE_MODEL_HPP
#define PICOOS_CALCULATOR_WORKSPACE_MODEL_HPP
#include "graph_model.hpp"

namespace picoos::calculator {
struct WorkspaceDocument {
    GraphDocument graph{};
    std::array<std::array<char, 25>, 6> lists{};
    bool degrees{true}, complex{};
    NumberFormat format{NumberFormat::normal};
    std::uint8_t precision{12U};
    void reset() {
        graph.reset();
        degrees = true;
        complex = false;
        format = NumberFormat::normal;
        precision = 12U;
        for (std::size_t i = 0; i < lists.size(); ++i) {
            lists[i].fill('\0');
            lists[i][0] = 'L';
            lists[i][1] = static_cast<char>('1' + i);
        }
    }
    std::string_view list(std::size_t i) const { return lists[i].data(); }
};
constexpr std::size_t workspace_payload_size = 791U;
inline void encode_workspace(const WorkspaceDocument& doc,
                             std::array<std::uint8_t, workspace_payload_size>& bytes) {
    bytes.fill(0U);
    bytes[0] = doc.degrees ? 1U : 0U;
    bytes[1] = doc.complex ? 1U : 0U;
    bytes[3] = static_cast<std::uint8_t>(doc.format);
    bytes[790] = doc.precision;
    bytes[2] =
        static_cast<std::uint8_t>((doc.graph.grid ? 1U : 0U) | (doc.graph.axes ? 2U : 0U) |
                                  (doc.graph.connected ? 4U : 0U) | (doc.graph.scatter ? 8U : 0U));
    const double values[]{doc.graph.window.x_min, doc.graph.window.x_max, doc.graph.window.y_min,
                          doc.graph.window.y_max, doc.graph.table_start,  doc.graph.table_step};
    for (std::size_t i = 0; i < 6; ++i)
        detail::put64(bytes.data() + 4 + i * 8, std::bit_cast<std::uint64_t>(values[i]));
    std::size_t p = 52U;
    for (const auto& fn : doc.graph.functions) {
        bytes[p++] = fn.enabled ? 1U : 0U;
        for (char c : fn.expression) bytes[p++] = static_cast<std::uint8_t>(c);
    }
    for (const auto& name : doc.lists)
        for (char c : name) bytes[p++] = static_cast<std::uint8_t>(c);
}
inline bool decode_workspace(std::span<const std::uint8_t> bytes, WorkspaceDocument& doc) {
    if (bytes.size() != workspace_payload_size || bytes[0] > 1 || bytes[1] > 1 || bytes[2] > 15 ||
        bytes[3] > 2 || bytes[790] < 1 || bytes[790] > 14)
        return false;
    WorkspaceDocument next;
    next.reset();
    next.degrees = bytes[0] != 0;
    next.complex = bytes[1] != 0;
    next.format = static_cast<NumberFormat>(bytes[3]);
    next.precision = bytes[790];
    next.graph.grid = (bytes[2] & 1) != 0;
    next.graph.axes = (bytes[2] & 2) != 0;
    next.graph.connected = (bytes[2] & 4) != 0;
    next.graph.scatter = (bytes[2] & 8) != 0;
    double* values[]{&next.graph.window.x_min, &next.graph.window.x_max, &next.graph.window.y_min,
                     &next.graph.window.y_max, &next.graph.table_start,  &next.graph.table_step};
    for (std::size_t i = 0; i < 6; ++i)
        *values[i] = std::bit_cast<double>(detail::get64(bytes.data() + 4 + i * 8));
    if (!next.graph.window.valid() || !detail::finite(next.graph.table_start) ||
        !detail::finite(next.graph.table_step) || next.graph.table_step == 0)
        return false;
    std::size_t p = 52U;
    for (auto& fn : next.graph.functions) {
        if (bytes[p] > 1) return false;
        fn.enabled = bytes[p++] != 0;
        for (char& c : fn.expression) c = static_cast<char>(bytes[p++]);
        if (fn.expression.back() != 0) return false;
    }
    for (auto& name : next.lists) {
        for (char& c : name) c = static_cast<char>(bytes[p++]);
        if (name.back() != 0 || !valid_variable_name(name.data())) return false;
        if (variable_names_equal(name.data(), "I") || variable_names_equal(name.data(), "ANS") ||
            variable_names_equal(name.data(), "PI") || variable_names_equal(name.data(), "EULER"))
            return false;
    }
    doc = next;
    return true;
}
}  // namespace picoos::calculator
#endif
