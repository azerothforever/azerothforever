/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "test_modern_realm_helpers.h"
#include <algorithm>
#include <array>
#include <iostream>

using namespace Forever::Bnet;
using namespace TestRealm;

template <typename Message>
GameUtilityReply Call(ModernGameUtilities& service, unsigned method, Message const& request,
    std::span<AuthorizedGameAccount const> accounts)
{
    auto bytes = request.SerializeAsString();
    return service.Handle(method, {reinterpret_cast<std::uint8_t const*>(bytes.data()), bytes.size()}, accounts);
}

wire::UtilityProcessTaskResponse Result(GameUtilityReply const& reply)
{
    wire::UtilityProcessTaskResponse result;
    Check(reply.Status == 0 && result.ParseFromString(reply.Payload), "utility response invalid");
    return result;
}

int main()
{
    try
    {
        // Independent byte-level fixture verifies generated fields, not just round-trip consistency.
        auto raw = Command("x", "y").SerializeAsString();
        std::array<unsigned char, 10> expected{0x0A, 0x08, 0x0A, 0x01, 'x', 0x12, 0x03, 0x22, 0x01, 'y'};
        Check(raw.size() == expected.size() &&
            std::equal(raw.begin(), raw.end(), expected.begin(), [](char a, unsigned char b)
                { return static_cast<unsigned char>(a) == b; }), "v2 attribute wire differs");

        auto catalog = Catalog();
        Check(catalog->SubRegions(2) == std::vector<std::string>{"70-1-70"} &&
            catalog->SubRegions(1).empty() && catalog->SubRegions(3) == std::vector<std::string>{"70-1-71"},
            "realm region filter");
        auto direct = Decode(catalog->RealmList(2, SubRegion), "JSONRealmListUpdates:");
        auto const& entry = direct.at("updates").as_array().at(0).as_object().at("update").as_object();
        Check(entry.at("name").as_string() == "Offline Synthetic Realm" && entry.at("populationState").as_int64() == 0 &&
            entry.at("version").as_object().at("versionBuild").as_int64() == 71619 &&
            entry.at("cfgContentSetID").as_int64() == 137 && entry.at("superDistrictID").as_int64() == 2,
            "offline explicit realm metadata differs");
        Check(Decode(catalog->RealmList(3, SubRegion), "JSONRealmListUpdates:").at("updates").as_array().empty(),
            "realm leaked to wrong account region");
        bool invalid = false;
        try { ModernRealmCatalog bad({{2, Address, 71542, "Wrong build", 1, 1, 1, 1, 137, 2}}); }
        catch (std::invalid_argument const&) { invalid = true; }
        Check(invalid, "wrong catalog build accepted");
        invalid = false;
        try { ModernRealmCatalog bad({{2, Address, 71619, "Duplicate", 1, 1, 1, 1, 137, 2},
            {3, Address, 71619, "Duplicate", 1, 1, 1, 1, 137, 2}}); }
        catch (std::invalid_argument const&) { invalid = true; }
        Check(invalid, "duplicate realm address accepted");
        for (auto bad : std::vector<ModernRealmInfo>{
            {2, Address, 71619, "Wrong pair", 1, 1, 1, 1, 136, 2},
            {2, Address, 71619, "Wrong category", 1, 54, 1, 1, 137, 2},
            {2, Address, 71619, "Wrong rules", 1, 1, 15, 1, 137, 2}})
        {
            bool rejected = false;
            try { ModernRealmCatalog invalidCatalog({std::move(bad)}); }
            catch (std::invalid_argument const&) { rejected = true; }
            Check(rejected, "unverified cfg IDs accepted");
        }
        ModernRealmCatalog duplicateContent({{2, Address, 71619, "Second real district", 1, 1, 1, 1, 136, 14}});
        Check(duplicateContent.SubRegions(2).size() == 1, "verified second content/district pair rejected");


        ModernGameUtilities service(catalog);
        std::array accounts{AuthorizedGameAccount{501,2}};
        std::array wrongAccounts{AuthorizedGameAccount{999,3}};
        wire::UtilityGetAllValuesRequest all;
        all.set_attribute_key("Command_RealmListRequest_v1_reference");
        auto response = Call(service, 2, all, accounts);
        wire::UtilityGetAllValuesResponse allResult;
        Check(response.Status == 0 && allResult.ParseFromString(response.Payload) &&
            allResult.attribute_value_size() == 1 && allResult.attribute_value(0).string_value() == SubRegion,
            "authenticated subregion discovery");
        Check(Call(service, 2, all, {}).Status == 3, "no accounts discovery");
        auto list = Command("Command_RealmListRequest_v1", SubRegion);
        Check(Call(service, 1, list, accounts).Status == 3, "list without selection accepted");
        Check(Call(service, 1, Ticket(999,2), accounts).Status == 0x8000006E, "unauthorized id accepted");
        Check(Call(service, 1, Ticket(501,3), accounts).Status == 0x8000006E, "unauthorized region accepted");
        Check(Call(service, 1, Ticket(501,2,71542), accounts).Status == 0x80000132, "wrong build accepted");
        Check(Call(service, 1, Ticket(501,2,71619,0x783836), accounts).Status == 0x80000132, "wrong arch accepted");
        Check(Call(service, 1, Ticket(501,2,71619,0x783634,31), accounts).Status == 0x80000132, "short secret accepted");
        auto duplicate = Ticket(501,2);
        *duplicate.add_attribute() = duplicate.attribute(1);
        Check(Call(service, 1, duplicate, accounts).Status == 0xBC5, "duplicate identity accepted");
        auto extra = list;
        *extra.add_payload() = extra.attribute(0);
        Check(Call(service, 1, extra, accounts).Status == 0xBC5, "unexpected payload accepted");
        auto unknown = Command("Command_Unknown_v1");
        Check(Call(service, 1, unknown, accounts).Status == 0xBC7, "unsupported command not rejected");

        auto ticket = Result(Call(service, 1, Ticket(501,2), accounts));
        std::string marker = "AuthRealmListTicket"; marker.push_back('\0');
        Check(ticket.result_size() == 1 && ticket.result(0).name() == "Param_RealmListTicket" &&
            ticket.result(0).value().blob_value() == marker, "realm ticket marker mismatch");
        auto listed = Result(Call(service, 1, list, accounts));
        Check(listed.result_size() == 2 && listed.result(0).name() == "Param_RealmList" &&
            listed.result(1).name() == "Param_CharacterCountList", "realm list shape");
        Check(Decode(listed.result(0).value().blob_value(), "JSONRealmListUpdates:").at("updates").as_array().size() == 1 &&
            Decode(listed.result(1).value().blob_value(), "JSONRealmCharacterCountList:").at("counts").as_array().empty(),
            "realm list or character count content");
        auto districts = Result(Call(service, 1, Command("Command_SuperDistrictListRequest_v1"), accounts));
        auto district = Decode(districts.result(0).value().blob_value(), "JSONSuperDistrictList:");
        Check(district.at("superDistricts").as_array().size() == 1 &&
            district.at("superDistricts").as_array()[0].as_object().at("disallowLogin").as_bool(),
            "unverified world marked available");
        auto proxies = Result(Call(service, 1, Command("Command_FetchBleepProxiesRequest_v1"), accounts));
        Check(Decode(proxies.result(0).value().blob_value(), "JSONBleepProxyList:").at("proxies").as_array().empty(),
            "fake proxy entry");
        auto join = Call(service, 1, Command("Command_RealmJoinRequest_v1"), accounts);
        Check(join.Status == 0x800000E1 && join.Payload.empty(), "unverified world granted");
        Check(Call(service, 1, list, wrongAccounts).Status == 3 &&
            Call(service, 1, list, accounts).Status == 3, "revoked selection survived");

        ModernGameUtilities empty;
        response = Call(empty, 2, all, accounts);
        Check(response.Status == 0 && allResult.ParseFromString(response.Payload) &&
            allResult.attribute_value_size() == 0, "default real realm fabricated");
        std::cout << "Realm v2 typed wire, strict selection, offline catalog, zlib JSON and deny-join passed\n";
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
