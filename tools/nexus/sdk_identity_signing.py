"""Add a narrow domain-bound signing API inside a temporary pinned libzt wrapper.

Only the existing native node signs. Neither private identity nor seed is
serialized/exported by the new API. Keep the core source and production
distribution untouched. The pinned wrapper hashes are mandatory.
"""
from pathlib import Path
import subprocess
import sys

BASE = "a707ea6ae0910efdc1125d04758c411e2e9ea4f9"
CHECKS = {
    "include/ZeroTierSockets.h": {"ba9732ae575f94e6af58caa2a4ddcdb1c9eddcf8"},
    "src/Controls.cpp": {"8aa0a722782384115d9f2d959f46a2e1aa965aa4"},
    "src/NodeService.hpp": {"c600bbc6caec2bf10b62f487bbc85cd1b77382d9"},
    # Second hash is exactly the previously reviewed 1.16.2 constructor adaptation.
    "src/NodeService.cpp": {"036f40603b831278ff0ceaf628bf41395cc5fd51", "db892252ac2db59ddce97a89ae9010af0c241c65"},
}

decl = "int signNexusIdentityChallenge(uint64_t net_id, const unsigned char* challenge, unsigned int len, unsigned char* proof, unsigned int proof_len);"
api = "ZTS_API int ZTCALL zts_nexus_sign_identity_challenge(uint64_t net_id, const unsigned char* challenge, unsigned int len, unsigned char* proof, unsigned int proof_len);"
method = """
// DSRM private diagnostic: only sign the reserved, fixed-width identity
// possession transcript for the current node and a ready network. No key
// material is copied to the caller.
int NodeService::signNexusIdentityChallenge(uint64_t net_id, const unsigned char* challenge, unsigned int len, unsigned char* proof, unsigned int proof_len)
{
    static const char domain[] = "DSRM-NEXUS-IDENTITY-v1";
    constexpr unsigned int expected = sizeof(domain) + 16 + 10 + 16 + 32;
    if (net_id == 0 || !_node || !challenge || !proof || len != expected || proof_len != 96 ||
        networkIsReady(net_id) != 1 || !_node->identity().hasPrivate()) {
        return ZTS_ERR_ARG;
    }
    char binding[27] = {};
    if (std::snprintf(binding, sizeof(binding), "%016llx%010llx",
            static_cast<unsigned long long>(net_id),
            static_cast<unsigned long long>(_node->address())) != 26 ||
        std::memcmp(challenge, domain, sizeof(domain)) != 0 ||
        std::memcmp(challenge + sizeof(domain), binding, 26) != 0) {
        return ZTS_ERR_ARG;
    }
    try {
        const auto signature = _node->identity().sign(challenge, len);
        static_assert(sizeof(signature.data) == 96, "Unsupported identity signature ABI");
        std::memcpy(proof, signature.data, 96);
        return ZTS_ERR_OK;
    } catch (...) {
        return ZTS_ERR_GENERAL;
    }
}
"""
control = """
int zts_nexus_sign_identity_challenge(uint64_t net_id, const unsigned char* challenge,
    unsigned int len, unsigned char* proof, unsigned int proof_len)
{
    ACQUIRE_SERVICE(ZTS_ERR_SERVICE);
    return zts_service->signNexusIdentityChallenge(net_id, challenge, len, proof, proof_len);
}

"""

def git(root, *cmd):
    return subprocess.check_output(["git", "-C", str(root), *cmd], text=True).strip()

def once(data, needle, replacement):
    if data.count(needle) != 1:
        raise RuntimeError("SDK signing patch context mismatch")
    return data.replace(needle, replacement)

def main(root):
    if git(root,"rev-parse","HEAD") != BASE:
        raise RuntimeError("Unexpected libzt revision")
    for relative, allowed in CHECKS.items():
        if git(root,"hash-object",relative) not in allowed:
            raise RuntimeError("Unexpected SDK source blob: "+relative)
    header=root/"include/ZeroTierSockets.h"
    anchor="ZTS_API int ZTCALL zts_node_get_id_pair(char* key, unsigned int* key_dst_len);"
    header.write_text(once(header.read_text(),anchor,anchor+"\n\n/* DSRM private diagnostic only; never exports identity secrets. */\n"+api))
    service_h=root/"src/NodeService.hpp"
    anchor="    int getIdentity(char* keypair, unsigned int* len);"
    service_h.write_text(once(service_h.read_text(),anchor,anchor+"\n    "+decl))
    service=root/"src/NodeService.cpp"
    anchor="int NodeService::getIdentity(char* keypair, unsigned int* len)"
    service.write_text(once(service.read_text(),anchor,method+"\n"+anchor).replace(
        '#include "NodeService.hpp"', '#include "NodeService.hpp"\n#include <cstdio>\n#include <cstring>',1))
    c=root/"src/Controls.cpp"
    anchor="int zts_node_get_id_pair(char* key, unsigned int* key_dst_len)"
    c.write_text(once(c.read_text(),anchor,control+anchor))

if __name__=="__main__":
    main(Path(sys.argv[1]).resolve(strict=True))
