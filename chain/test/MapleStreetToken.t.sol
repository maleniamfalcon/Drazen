// SPDX-License-Identifier: MIT
pragma solidity ^0.8.24;

import {Test} from "forge-std/Test.sol";
import {MapleStreetToken} from "../src/MapleStreetToken.sol";

contract MapleStreetTokenTest is Test {
    MapleStreetToken token;
    address aisha = makeAddr("aisha");
    address omar  = makeAddr("omar");
    address sam   = makeAddr("sam");      // never whitelisted
    address hacker = makeAddr("hacker");

    function setUp() public {
        token = new MapleStreetToken();   // this test contract is the owner (the platform)
        token.setWhitelisted(aisha, true);
        token.setWhitelisted(omar, true);
    }

    function test_WholeTokensOnly() public view {
        assertEq(token.decimals(), 0);
        assertEq(token.symbol(), "MAPLE");
    }

    function test_MintToWhitelisted() public {
        token.mint(aisha, 350);
        assertEq(token.balanceOf(aisha), 350);
        assertEq(token.totalSupply(), 350);
    }

    function test_MintPastMaxSupplyFails() public {
        token.mint(aisha, 1500);
        vm.expectRevert(bytes("exceeds max supply"));
        token.mint(omar, 101);            // 1,500 + 101 > 1,600
    }

    function test_MintToNotWhitelistedFails() public {
        vm.expectRevert(bytes("receiver not whitelisted"));
        token.mint(sam, 10);
    }

    function test_ForcedTransferBetweenWhitelisted() public {
        token.mint(aisha, 350);
        token.forcedTransfer(aisha, omar, 50);
        assertEq(token.balanceOf(aisha), 300);
        assertEq(token.balanceOf(omar), 50);
    }

    function test_ForcedTransferToNotWhitelistedFails() public {
        token.mint(aisha, 350);
        vm.expectRevert(bytes("receiver not whitelisted"));
        token.forcedTransfer(aisha, sam, 10);
    }

    function test_OnlyOwnerCanForceTransfer() public {
        token.mint(aisha, 350);
        vm.prank(hacker);                 // pretend the next call comes from 'hacker'
        vm.expectRevert();
        token.forcedTransfer(aisha, hacker, 350);
    }

    function test_OnlyOwnerCanMint() public {
        vm.prank(hacker);
        vm.expectRevert();
        token.mint(hacker, 100);
    }

    function test_InvestorCannotSendToUnapprovedWallet() public {
        token.mint(aisha, 350);
        vm.prank(aisha);                  // Aisha tries to send directly from her own wallet
        vm.expectRevert(bytes("receiver not whitelisted"));
        token.transfer(sam, 10);
    }

    function test_RemovedFromWhitelistIsFrozen() public {
        token.mint(aisha, 350);
        token.setWhitelisted(aisha, false);   // e.g. KYC expired
        vm.expectRevert(bytes("sender not whitelisted"));
        token.forcedTransfer(aisha, omar, 10);
    }
}
