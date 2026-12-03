package dart_objects;

public class DartObject {

    private Object obj = this;

    public DartObject() {}

    public DartObject(DartObject other) {
        this.obj = other;
    }

    public Object getObject() {
        return obj;
    }

    public DartObject get() {
        return this;
    }

    public void set(Object other) {
        this.obj = other;
    }

    public void set(DartObject other) {
        this.obj = other.obj;
    }


    public DartString dartToString() {
        return new DartString("Instance of '" + getClass().getSimpleName() + "'");
    }


    public DartInt dartHashCode() {
        return new DartInt(obj.hashCode());
    }

    //операторы
    // я дединсайд я мертв внутри
    public DartBool equal(DartObject other) {
        return new DartBool(obj.equals(other.obj));
    }
}
