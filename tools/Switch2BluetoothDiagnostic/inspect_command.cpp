#include "commands.h"
#include "find_controller.h"
#include "options.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/gatt_info.h"
#include "switch2/common/console.h"

#include <expected>
#include <print>
#include <string>
#include <vector>

namespace switch2::diagnostic
{
namespace
{

using common::Describe;

std::string JoinProperties(const std::vector<std::string>& properties)
{
    std::string result;
    for (const auto& property : properties)
    {
        if (!result.empty())
        {
            result += ", ";
        }
        result += property;
    }
    return result;
}

// Returns false if part of the service could not be listed.
bool PrintService(const bluetooth::GattServiceInfo& service)
{
    bool complete = true;
    std::println("\nService {:#06x} {}", service.handle, service.uuid);
    for (const auto& characteristic : service.characteristics)
    {
        std::println("  Characteristic {:#06x} {} ({})", characteristic.handle, characteristic.uuid,
                     JoinProperties(characteristic.properties));
        for (const auto& descriptor : characteristic.descriptors)
        {
            std::println("    Descriptor {:#06x} {}", descriptor.handle, descriptor.uuid);
        }
        if (characteristic.error)
        {
            std::println("    could not be listed: {}", Describe(*characteristic.error));
            complete = false;
        }
    }
    if (service.error)
    {
        std::println("  could not be listed: {}", Describe(*service.error));
        complete = false;
    }
    return complete;
}

} // namespace

Result Scan(const Options& options)
{
    std::println("Scanning for {}...", options.duration);
    return FindControllers({.duration = options.duration, .onAdvertisement = {}, .settleTime = {}},
                           options)
        .transform([](const auto& /*found*/) {});
}

Result Inspect(const Options& options)
{
    const auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    const auto services = connection->ListServices();
    if (!services)
    {
        return std::unexpected(Describe(services.error()));
    }
    PrintLinkParameters(*connection);

    bool complete = true;
    for (const auto& service : *services)
    {
        complete = PrintService(service) && complete;
    }
    if (connection->WasDisconnected())
    {
        return std::unexpected("the controller disconnected, so the listing may be incomplete");
    }
    if (!complete)
    {
        return std::unexpected("the listing is incomplete");
    }
    return {};
}

} // namespace switch2::diagnostic
