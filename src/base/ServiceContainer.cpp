#include "ServiceContainer.h"

namespace service {

ServiceContainer& getGlobalContainer() {
    static ServiceContainer container;
    return container;
}

} // namespace service
