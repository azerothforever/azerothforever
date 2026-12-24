/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Protocol reference: TrinityCore / Karrz1/ForeverCore@719197e GameUtilities v2, RealmList.proto,
 * ProtobufJSON, ClientBuildInfo and BattlenetRpcErrorCodes.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernGameUtilities.h"
#include "ForeverClientBuild.h"
#include "bnet_game_utilities_v2.pb.h"
#include <boost/json.hpp>
#include <openssl/crypto.h>
#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <set>

namespace Forever::Bnet
{
namespace
{
namespace wire = ::forever::bnet::wire;
namespace json = boost::json;
constexpr std::uint32_t Ok = 0, Denied = 3, InvalidMethod = 0xBC3, Malformed = 0xBC5, NotImplemented = 0xBC7;
constexpr std::uint32_t InvalidIdentity = 0x8000006E, TicketDenied = 0x80000132,
    NotPermittedOnRealm = 0x800000E1, SerializeError = 0x80000073;
constexpr std::size_t MaxUtilityBytes = 64 * 1024;
constexpr std::size_t MaxAttributeBytes = 8192;
constexpr std::array<std::string_view, 6> Commands = {
    "Command_RealmListTicketRequest_v1", "Command_RealmListRequest_v1", "Command_RealmJoinRequest_v1",
    "Command_FetchBleepProxiesRequest_v1", "Command_SuperDistrictListRequest_v1", "Command_LastCharPlayedRequest_v1"
};

template <typename Message>
GameUtilityReply Encode(Message const& message)
{
    std::string payload;
    if (!message.SerializeToString(&payload))
        return {SerializeError, {}};
    return {Ok, std::move(payload)};
}

void AddBlob(wire::UtilityProcessTaskResponse& response, std::string_view name, std::string value)
{
    auto* attribute = response.add_result();
    attribute->set_name(name.data(), name.size());
    attribute->mutable_value()->set_blob_value(std::move(value));
}

constexpr std::uint32_t FourCC(std::string_view text)
{
    std::uint32_t value = 0;
    for (unsigned char c : text)
        value = (value << 8) | c;
    return value;
}

bool IsAuthorized(std::span<AuthorizedGameAccount const> accounts, AuthorizedGameAccount selected)
{
    return std::any_of(accounts.begin(), accounts.end(), [selected](auto entry)
        { return entry.Id == selected.Id && entry.Region == selected.Region; });
}

bool ValidAccounts(std::span<AuthorizedGameAccount const> accounts)
{
    if (accounts.empty() || accounts.size() > 64)
        return false;
    std::set<std::uint64_t> ids;
    for (auto const& account : accounts)
        if (!account.Id || !account.Region || !ids.insert(account.Id).second)
            return false;
    return true;
}

std::string_view CommandName(std::string_view name)
{
    for (auto command : Commands)
    {
        if (name == command)
            return command;
        if (name.starts_with(command) && name.size() > command.size() + 1 && name[command.size()] == '_')
        {
            auto suffix = name.substr(command.size() + 1);
            if (suffix.size() <= 32 && std::all_of(suffix.begin(), suffix.end(), [](unsigned char c)
                { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-'; }))
                return command;
        }
    }
    return {};
}

bool ValueShape(wire::UtilityVariant const& value)
{
    if (value.GetReflection()->GetUnknownFields(value).field_count())
        return false;
    switch (value.type_case())
    {
        case wire::UtilityVariant::kStringValue: return value.string_value().size() <= MaxAttributeBytes;
        case wire::UtilityVariant::kBlobValue: return value.blob_value().size() <= MaxAttributeBytes;
        case wire::UtilityVariant::kBoolValue:
        case wire::UtilityVariant::kIntValue:
        case wire::UtilityVariant::kFloatValue:
        case wire::UtilityVariant::kUintValue: return true;
        default: return false;
    }
}

std::optional<json::object> TaggedObject(std::string_view blob, std::string_view prefix)
{
    if (!blob.starts_with(prefix) || blob.size() > MaxAttributeBytes)
        return {};
    blob.remove_prefix(prefix.size());
    if (!blob.empty() && blob.back() == '\0')
        blob.remove_suffix(1);
    if (blob.empty() || blob.find('\0') != std::string_view::npos)
        return {};
    boost::system::error_code error;
    auto value = json::parse(blob, error);
    if (error || !value.is_object())
        return {};
    return std::move(value.as_object());
}

std::optional<std::uint32_t> UInt(json::object const& object, std::string_view key)
{
    auto* value = object.if_contains(key);
    if (!value)
        return {};
    std::uint64_t number = 0;
    if (value->is_uint64())
        number = value->as_uint64();
    else if (value->is_int64() && value->as_int64() >= 0)
        number = static_cast<std::uint64_t>(value->as_int64());
    else
        return {};
    if (number > std::numeric_limits<std::uint32_t>::max())
        return {};
    return static_cast<std::uint32_t>(number);
}

bool Text(json::object const& object, std::string_view key)
{
    auto* value = object.if_contains(key);
    return value && value->is_string() && !value->as_string().empty() && value->as_string().size() <= 128 &&
        std::none_of(value->as_string().begin(), value->as_string().end(), [](unsigned char c) { return c < 32 || c == 127; });
}

std::optional<AuthorizedGameAccount> Identity(wire::UtilityVariant const& value)
{
    if (!value.has_blob_value())
        return {};
    auto object = TaggedObject(value.blob_value(), "JSONRealmListTicketIdentity:");
    if (!object || object->size() != 2)
        return {};
    auto id = UInt(*object, "gameAccountID"), region = UInt(*object, "gameAccountRegion");
    if (!id || !*id || !region || !*region)
        return {};
    return AuthorizedGameAccount{*id, *region};
}

bool ClientInfo(wire::UtilityVariant const& value)
{
    if (!value.has_blob_value())
        return false;
    auto root = TaggedObject(value.blob_value(), "JSONRealmListTicketClientInformation:");
    if (!root || root->size() != 1)
        return false;
    auto* infoValue = root->if_contains("info");
    if (!infoValue || !infoValue->is_object())
        return false;
    auto const& info = infoValue->as_object();
    if (info.size() != 14 || UInt(info, "platform") != FourCC("Wn64") ||
        UInt(info, "platformType") != FourCC("Win") || UInt(info, "clientArch") != FourCC("x64") ||
        UInt(info, "systemArch") != FourCC("x64") || UInt(info, "textLocale") != FourCC("zhCN") ||
        UInt(info, "versionDataBuild") != TargetBuild || !UInt(info, "currentTime") ||
        !UInt(info, "audioLocale").value_or(0) || !Text(info, "buildVariant") ||
        !Text(info, "timeZone") || !Text(info, "systemVersion"))
        return false;
    auto type = UInt(info, "type");
    // Distinct known variants, not a claim that either has verified World build auth material.
    if (type != FourCC("WoW") && type != FourCC("WoWC"))
        return false;
    auto* version = info.if_contains("version");
    if (!version || !version->is_object())
        return false;
    auto const& ver = version->as_object();
    if (ver.size() != 4 || UInt(ver, "versionMajor") != 1 || UInt(ver, "versionMinor") != 60 ||
        UInt(ver, "versionRevision") != 1 || UInt(ver, "versionBuild") != TargetBuild)
        return false;
    // The reference's custom ProtobufJSON uses byte arrays, not protobuf's base64 JSON mapping.
    auto* secret = info.if_contains("secret");
    if (!secret || !secret->is_array() || secret->as_array().size() != 32)
        return false;
    bool nonzero = false;
    for (auto const& byte : secret->as_array())
    {
        std::int64_t number = -1;
        if (byte.is_int64())
            number = byte.as_int64();
        else if (byte.is_uint64() && byte.as_uint64() <= 255)
            number = static_cast<std::int64_t>(byte.as_uint64());
        if (number < 0 || number > 255)
            return false;
        nonzero = nonzero || number != 0;
    }
    return nonzero;
}

struct WipeRequest
{
    wire::UtilityProcessTaskRequest& Request;
    ~WipeRequest()
    {
        for (auto* list : {Request.mutable_attribute(), Request.mutable_payload()})
            for (auto& attr : *list)
                if (attr.has_value() && attr.value().has_blob_value())
                {
                    auto* blob = attr.mutable_value()->mutable_blob_value();
                    OPENSSL_cleanse(blob->data(), blob->size());
                }
    }
};
}

ModernGameUtilities::ModernGameUtilities(std::shared_ptr<ModernRealmCatalog const> catalog)
    : _catalog(catalog ? std::move(catalog) : std::make_shared<ModernRealmCatalog const>())
{
}

GameUtilityReply ModernGameUtilities::Handle(std::uint32_t method, std::span<std::uint8_t const> payload,
    std::span<AuthorizedGameAccount const> accounts)
{
    if (!ValidAccounts(accounts))
    {
        _selected.reset();
        return {Denied, {}};
    }
    if (_selected && !IsAuthorized(accounts, *_selected))
    {
        _selected.reset();
        return {Denied, {}};
    }
    if (payload.size() > MaxUtilityBytes)
        return {Malformed, {}};

    if (method == 2)
    {
        wire::UtilityGetAllValuesRequest request;
        if (!request.ParseFromArray(payload.data(), static_cast<int>(payload.size())) ||
            !request.has_attribute_key() || request.GetReflection()->GetUnknownFields(request).field_count())
            return {Malformed, {}};
        if (CommandName(request.attribute_key()) != Commands[1])
            return {NotImplemented, {}};
        std::set<std::string> subRegions;
        for (auto const& account : accounts)
            for (auto& name : _catalog->SubRegions(account.Region))
                subRegions.insert(std::move(name));
        wire::UtilityGetAllValuesResponse response;
        for (auto const& region : subRegions)
            response.add_attribute_value()->set_string_value(region);
        return Encode(response);
    }
    if (method != 1)
        return {InvalidMethod, {}};

    wire::UtilityProcessTaskRequest request;
    WipeRequest wipe{request};
    if (!request.ParseFromArray(payload.data(), static_cast<int>(payload.size())) ||
        request.attribute_size() < 1 || request.attribute_size() > 16 || request.payload_size() ||
        request.GetReflection()->GetUnknownFields(request).field_count())
        return {Malformed, {}};

    std::map<std::string_view, wire::UtilityVariant const*> attributes;
    std::string_view command;
    for (auto const& attribute : request.attribute())
    {
        if (!attribute.has_name() || attribute.name().empty() || attribute.name().size() > 128 ||
            !attribute.has_value() || !ValueShape(attribute.value()) ||
            attribute.GetReflection()->GetUnknownFields(attribute).field_count())
            return {Malformed, {}};
        std::string_view name = attribute.name();
        if (name.starts_with("Command_"))
        {
            if (!command.empty())
                return {Malformed, {}};
            command = CommandName(name);
            if (command.empty())
                return {NotImplemented, {}};
            name = command;
        }
        if (!attributes.emplace(name, &attribute.value()).second)
            return {Malformed, {}};
    }
    if (command.empty())
        return {Malformed, {}};

    auto param = [&attributes](std::string_view name) -> wire::UtilityVariant const*
    {
        auto it = attributes.find(name);
        return it != attributes.end() ? it->second : nullptr;
    };
    auto* commandValue = param(command);
    wire::UtilityProcessTaskResponse response;

    if (command == Commands[0])
    {
        // Selection attempt invalidates any old choice; only an exact still-authorized mapping can replace it.
        _selected.reset();
        auto* input = param("Param_Identity");
        auto* client = param("Param_ClientInfo");
        auto selected = input ? Identity(*input) : std::nullopt;
        if (attributes.size() != 3 || !selected || !IsAuthorized(accounts, *selected))
            return {InvalidIdentity, {}};
        if (!client || !ClientInfo(*client))
            return {TicketDenied, {}};
        _selected = selected;
        std::string marker = "AuthRealmListTicket";
        marker.push_back('\0');
        AddBlob(response, "Param_RealmListTicket", std::move(marker));
        return Encode(response);
    }
    if (command == Commands[3])
    {
        if (attributes.size() != 1)
            return {Malformed, {}};
        AddBlob(response, "Param_BleepProxyList", ModernRealmCatalog::EmptyBleepProxies());
        return Encode(response);
    }

    if (!_selected)
        return {Denied, {}};

    if (command == Commands[2])
        return {NotPermittedOnRealm, {}}; // No legitimate World join grant path yet.
    if (command == Commands[1])
    {
        if (attributes.size() != 1 || !commandValue->has_string_value())
            return {Malformed, {}};
        AddBlob(response, "Param_RealmList", _catalog->RealmList(_selected->Region, commandValue->string_value()));
        AddBlob(response, "Param_CharacterCountList", ModernRealmCatalog::EmptyCharacterCounts());
    }
    else if (command == Commands[4])
    {
        if (attributes.size() != 1)
            return {Malformed, {}};
        AddBlob(response, "Param_SuperDistrictList", _catalog->SuperDistrictList(_selected->Region));
    }
    else if (command == Commands[5])
    {
        if (!commandValue->has_string_value() || (attributes.size() != 1 &&
            (attributes.size() != 2 || !param("Param_ContentSetIDFilter"))))
            return {Malformed, {}};
        // No real last-character record has been integrated. Do not invent one.
    }
    else
        return {NotImplemented, {}};
    return Encode(response);
}
}
