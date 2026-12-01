// SPDX-License-Identifier: MIT
pragma solidity ^0.8.24;

import {ERC20} from "@openzeppelin/contracts/token/ERC20/ERC20.sol";
import {Ownable} from "@openzeppelin/contracts/access/Ownable.sol";

/// @title One permissioned token for one tokenized asset.
/// @notice Same rules as MapleStreetToken (whitelist, owner-only mint and forcedTransfer,
///         whole tokens), but the name, symbol and supply are set when it's created.
contract AssetToken is ERC20, Ownable {
    uint256 public immutable MAX_SUPPLY;
    mapping(address => bool) public whitelisted;

    event WhitelistUpdated(address indexed account, bool allowed);
    event ForcedTransfer(address indexed from, address indexed to, uint256 amount);

    /// @param owner_ who controls the token. The factory passes the platform wallet here.
    constructor(string memory name_, string memory symbol_, uint256 maxSupply_, address owner_)
        ERC20(name_, symbol_) Ownable(owner_)
    {
        require(maxSupply_ > 0, "max supply must be > 0");
        MAX_SUPPLY = maxSupply_;
    }

    function decimals() public pure override returns (uint8) {
        return 0;
    }

    function setWhitelisted(address account, bool allowed) external onlyOwner {
        whitelisted[account] = allowed;
        emit WhitelistUpdated(account, allowed);
    }

    function mint(address to, uint256 amount) external onlyOwner {
        require(totalSupply() + amount <= MAX_SUPPLY, "exceeds max supply");
        _mint(to, amount);
    }

    function forcedTransfer(address from, address to, uint256 amount) external onlyOwner {
        _transfer(from, to, amount);
        emit ForcedTransfer(from, to, amount);
    }

    function _update(address from, address to, uint256 value) internal override {
        if (from != address(0)) require(whitelisted[from], "sender not whitelisted");
        if (to != address(0)) require(whitelisted[to], "receiver not whitelisted");
        super._update(from, to, value);
    }
}

/// @title Deployed ONCE. Creates a new AssetToken for every asset added in the app.
contract AssetTokenFactory is Ownable {
    /// @notice symbol => that asset's token address. The app reads the new address from here.
    mapping(string => address) public tokenOf;

    event AssetTokenCreated(string symbol, address token);

    constructor() Ownable(msg.sender) {}

    function createAssetToken(string calldata name, string calldata symbol, uint256 maxSupply)
        external onlyOwner returns (address)
    {
        require(tokenOf[symbol] == address(0), "symbol already has a token");
        AssetToken token = new AssetToken(name, symbol, maxSupply, msg.sender);
        tokenOf[symbol] = address(token);
        emit AssetTokenCreated(symbol, address(token));
        return address(token);
    }
}
