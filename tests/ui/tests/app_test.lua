test("the app starts", function(t)
    t:frames(1)
    expect(t:screen()):contains("Nothing here yet")
end)
