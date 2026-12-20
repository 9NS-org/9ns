#include "ui/dialogs/PublicResolversDialog.h"
#include "ui/models/ServerProbe.h"

namespace {

PublicResolversDialog::Services productionServices(const std::string& hostname) {
    PublicResolversDialog::Services services;
    services.load = [](bool refresh, std::string& error) { return resolvers::loadAll(refresh, error); };
    services.probe = serverProbe(hostname);
    return services;
}

}

PublicResolversDialog::PublicResolversDialog(Config& config, const Config& preferences, QWidget* parent)
    : PublicResolversDialog(config, productionServices(preferences.testHostname), parent) {
    jobs_->setConcurrentChecks(preferences.concurrentServerChecks);
}
