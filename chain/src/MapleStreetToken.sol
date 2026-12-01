// SPDX-License-Identifier: MIT
pragma solidity ^0.8.24;

import {ERC20} from "@openzeppelin/contracts/token/ERC20/ERC20.sol";
import {Ownable} from "@openzeppelin/contracts/access/Ownable.sol";

/// @title 1427 Maple St Token (MAPLE)
/// @notice A permissioned token for one tokenized property: $80,000, 1,600 tokens at $50.
///
/// How it fits the C++ engine:
///   - The C++ compliance engine makes the decision (KYC, jurisdiction, lock-up, ownership cap).
///   - This contract enforces the hard minimum on-chain: only whitelisted (approved) wallets
///     can hold or move tokens, and the supply can never pass 1,600.
///   - The platform wallet (the owner) acts as the transfer agent: after the engine approves a
///     transfer, it calls forcedTransfer(). Investors don't need their own ETH or keys.
///     Real tokenized securities work this way (an issuer's agent can move tokens).
contract MapleStreetToken is ERC20, Ownable {
    /// @notice Same number as the C++ ledger's maxsupply_.
    uint256 public constant MAX_SUPPLY = 1600;

    /// @notice Wallets the platform has approved (passed KYC off-chain).
    mapping(address => bool) public whitelisted;

    event WhitelistUpdated(address indexed account, bool allowed);
    event ForcedTransfer(address indexed from, address indexed to, uint256 amount);

    constructor() ERC20("1427 Maple St Token", "MAPLE") Ownable(msg.sender) {}

    /// @notice Whole tokens only: 1 token = 1 unit, exactly like the C++ ledger.
    function decimals() public pure override returns (uint8) {
        return 0;
    }

    /// @notice Approve or remove a wallet. Only the platform can do this.
    function setWhitelisted(address account, bool allowed) external onlyOwner {
        whitelisted[account] = allowed;
        emit WhitelistUpdated(account, allowed);
    }

    /// @notice Issue tokens to an approved wallet, never past MAX_SUPPLY.
    function mint(address to, uint256 amount) external onlyOwner {
        require(totalSupply() + amount <= MAX_SUPPLY, "exceeds max supply");
        _mint(to, amount);
    }

    /// @notice Move tokens between two approved wallets on the investors' behalf.
    ///         Called by the C++ engine only after every compliance rule passed.
    function forcedTransfer(address from, address to, uint256 amount) external onlyOwner {
        _transfer(from, to, amount);
        emit ForcedTransfer(from, to, amount);
    }

    /// @dev Runs on every mint and transfer. Blocks any wallet that isn't whitelisted,
    ///      even if an investor tries to transfer directly from their own wallet.
    function _update(address from, address to, uint256 value) internal override {
        if (from != address(0)) require(whitelisted[from], "sender not whitelisted");
        if (to != address(0)) require(whitelisted[to], "receiver not whitelisted");
        super._update(from, to, value);
    }
}
