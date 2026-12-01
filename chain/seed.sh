#!/bin/bash
# seed.sh — give the 12 sample investors wallets, then whitelist and mint on Sepolia
# so the chain matches the GUI's "Load sample investors".
#
# Run from the rwa-token folder:   set -a; source .env; set +a; bash seed.sh
# Safe to run again: it checks the chain and skips anything already done.
# Needs in .env: SEPOLIA_RPC_URL, PRIVATE_KEY, TOKEN_ADDRESS
set -e

: "${SEPOLIA_RPC_URL:?missing - run: source .env}"
: "${PRIVATE_KEY:?missing - run: source .env}"
: "${TOKEN_ADDRESS:?missing - add TOKEN_ADDRESS=0x... to .env, then source .env}"

# Same order as the GUI's sample investors, so A0001 = Aisha ... A0012 = Grace
names=(  "Aisha Rahman" "Omar Siddiq" "Yusuf Karim" "Fatima Haddad" "James Carter" "Priya Nair" "Noah Bennett" "Layla Mansour" "Lena Vogel" "Wei Zhang" "Sam Ortiz" "Grace Okafor")
tokens=( 350            100           300           200             150            80           120            50              0            0           0           200)
# 1 = approved (KYC done and allowed country) -> whitelisted on-chain
# 0 = Lena (DE), Wei (CN), Sam (no KYC) stay off the whitelist, just like the C++ rules
approved=(1 1 1 1 1 1 1 1 0 0 0 1)

echo "id,name,wallet" > wallets.csv

for i in "${!names[@]}"; do
    id=$(printf "A%04d" $((i + 1)))

    # A demo wallet address made from the holder ID. Always the same for the same ID.
    # The platform moves tokens with forcedTransfer, so these wallets never sign anything.
    demo_key=$(cast keccak "maple-demo-$id")
    wallet=$(cast wallet address --private-key "$demo_key")
    echo "$id,${names[$i]},$wallet" >> wallets.csv

    if [ "${approved[$i]}" -eq 1 ]; then
        # Ask the chain first, so running this script again never repeats a step.
        listed=$(cast call "$TOKEN_ADDRESS" "whitelisted(address)(bool)" "$wallet" --rpc-url "$SEPOLIA_RPC_URL")
        if [ "$listed" = "true" ]; then
            echo "$id ${names[$i]}: already whitelisted"
        else
            echo "$id ${names[$i]}: whitelisting $wallet"
            cast send "$TOKEN_ADDRESS" "setWhitelisted(address,bool)" "$wallet" true \
                --rpc-url "$SEPOLIA_RPC_URL" --private-key "$PRIVATE_KEY" > /dev/null
            sleep 3   # let Sepolia catch up before the next transaction
        fi

        balance=$(cast call "$TOKEN_ADDRESS" "balanceOf(address)(uint256)" "$wallet" --rpc-url "$SEPOLIA_RPC_URL" | awk '{print $1}')
        if [ "$balance" -ge "${tokens[$i]}" ]; then
            echo "$id ${names[$i]}: already has $balance MAPLE"
        else
            need=$(( ${tokens[$i]} - balance ))
            echo "$id ${names[$i]}: minting $need MAPLE"
            cast send "$TOKEN_ADDRESS" "mint(address,uint256)" "$wallet" "$need" \
                --rpc-url "$SEPOLIA_RPC_URL" --private-key "$PRIVATE_KEY" > /dev/null
            sleep 3
        fi
    else
        echo "$id ${names[$i]}: not approved, left off the whitelist"
    fi
done

echo
echo "Total supply on-chain: $(cast call "$TOKEN_ADDRESS" 'totalSupply()(uint256)' --rpc-url "$SEPOLIA_RPC_URL") of 1600"
echo "Wallets saved to wallets.csv"
