package dart_objects;

public class DartString extends DartObject {

    private final String value;

    public DartString(String value) {
        this.value = value;
    }

    public String getValue() {
        return value;
    }


    @Override
    public DartString dartToString() {
        return this;
    }
}
